#include "ble_scanner.h"
#include "ble_device_memory.h"
#include "ble_scanner_policy.h"

#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"

static const char *TAG = "ble_scanner";

/* Forward declarations — implemented in ble_client.c */
extern bool ble_client_connect(const ble_addr_t *addr);
extern void ble_client_set_mac_filter(const uint8_t *mac_filter, bool is_set);

/* ------------------------------------------------------------------ */
/* State                                                                */
/* ------------------------------------------------------------------ */

typedef enum {
    SCAN_STATE_IDLE,
    SCAN_STATE_COLLECTING,
    SCAN_STATE_AUTO_CONNECTING,
    SCAN_STATE_WAITING_USER,
    SCAN_STATE_USER_SELECT,
    SCAN_STATE_DIRECT,
} scan_state_t;

static scan_state_t s_state = SCAN_STATE_IDLE;
static bool s_scanning = false;
static SemaphoreHandle_t s_mutex;

static scan_result_list_t s_results;
static known_device_list_t s_known;

static esp_timer_handle_t s_collect_timer;
static uint8_t s_collect_retries;

#define COLLECT_WINDOW_MS  3000
#define COLLECT_MAX_RETRIES 3

/* ------------------------------------------------------------------ */
/* Helpers                                                              */
/* ------------------------------------------------------------------ */

static bool is_known_mac(const uint8_t mac[6])
{
    for (int i = 0; i < s_known.count; i++) {
        if (memcmp(s_known.macs[i], mac, 6) == 0) return true;
    }
    return false;
}

static bool adv_has_uuid16(const uint8_t *data, uint8_t len, uint16_t target_uuid)
{
    uint8_t offset = 0;
    while (offset < len) {
        uint8_t ad_len = data[offset];
        if (ad_len == 0 || offset + ad_len >= len) break;
        uint8_t ad_type = data[offset + 1];
        if (ad_type == 0x02 || ad_type == 0x03) {
            for (uint8_t i = 2; i + 1 <= ad_len; i += 2) {
                uint16_t uuid = data[offset + i] | (data[offset + i + 1] << 8);
                if (uuid == target_uuid) return true;
            }
        }
        offset += ad_len + 1;
    }
    return false;
}

static void add_scan_result(const ble_addr_t *addr, int8_t rssi)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    /* Check for duplicate */
    for (int i = 0; i < s_results.count; i++) {
        if (memcmp(s_results.items[i].mac, addr->val, 6) == 0) {
            s_results.items[i].addr_type = addr->type;
            s_results.items[i].rssi = rssi;
            s_results.items[i].is_known = is_known_mac(addr->val);
            xSemaphoreGive(s_mutex);
            return;
        }
    }

    if (s_results.count < MAX_SCAN_RESULTS) {
        scan_result_t *r = &s_results.items[s_results.count];
        memcpy(r->mac, addr->val, 6);
        r->addr_type = addr->type;
        r->rssi = rssi;
        r->is_known = is_known_mac(addr->val);
        s_results.count++;
    }

    xSemaphoreGive(s_mutex);
}

static bool do_connect_addr(const ble_addr_t *addr)
{
    ble_gap_disc_cancel();
    s_scanning = false;
    s_state = SCAN_STATE_AUTO_CONNECTING;

    ble_client_set_mac_filter(addr->val, true);
    return ble_client_connect(addr);
}

static bool do_connect(const uint8_t mac[6], uint8_t addr_type)
{
    ble_addr_t addr;
    addr.type = addr_type;
    memcpy(addr.val, mac, 6);
    return do_connect_addr(&addr);
}

/* ------------------------------------------------------------------ */
/* Collect timer callback                                               */
/* ------------------------------------------------------------------ */

static void collect_timer_cb(void *arg)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    if (s_state != SCAN_STATE_COLLECTING) {
        xSemaphoreGive(s_mutex);
        return;
    }

    if (s_results.count == 0) {
        /* No devices found yet — retry */
        s_collect_retries++;
        if (s_collect_retries < COLLECT_MAX_RETRIES) {
            xSemaphoreGive(s_mutex);
            esp_timer_start_once(s_collect_timer, COLLECT_WINDOW_MS * 1000);
            return;
        }
        /* Max retries reached, keep scanning but enter waiting state */
        s_state = SCAN_STATE_WAITING_USER;
        xSemaphoreGive(s_mutex);
        ESP_LOGI(TAG, "No devices found after %ds, waiting for user or new devices",
                 COLLECT_WINDOW_MS * COLLECT_MAX_RETRIES / 1000);
        return;
    }

    if (s_results.count == 1 && s_known.count == 0) {
        /* Single device found, no known devices — auto-connect and remember */
        uint8_t mac[6];
        uint8_t addr_type = s_results.items[0].addr_type;
        memcpy(mac, s_results.items[0].mac, 6);
        xSemaphoreGive(s_mutex);

        ESP_LOGI(TAG, "Single device found, auto-connecting");
        do_connect(mac, addr_type);
        return;
    }

    /* Multiple devices, no known match — wait for user */
    s_state = SCAN_STATE_WAITING_USER;
    xSemaphoreGive(s_mutex);
    ESP_LOGI(TAG, "Multiple devices found (%d), waiting for user selection",
             s_results.count);
}

/* ------------------------------------------------------------------ */
/* GAP discovery callback                                               */
/* ------------------------------------------------------------------ */

static int ble_scanner_disc_cb(struct ble_gap_event *event, void *arg)
{
    if (event->type != BLE_GAP_EVENT_DISC) return 0;

    const struct ble_gap_disc_desc *disc = &event->disc;

    if (!adv_has_uuid16(disc->data, disc->length_data, 0xFFF0)) return 0;

    ESP_LOGD(TAG, "Found HT: %02x:%02x:%02x:%02x:%02x:%02x rssi=%d",
             disc->addr.val[5], disc->addr.val[4], disc->addr.val[3],
             disc->addr.val[2], disc->addr.val[1], disc->addr.val[0],
             disc->rssi);

    if (s_state == SCAN_STATE_DIRECT) {
        /* Direct reconnect mode — connect immediately */
        ESP_LOGI(TAG, "Reconnecting to known device");
        ble_gap_disc_cancel();
        s_scanning = false;
        if (ble_client_connect(&disc->addr)) {
            s_state = SCAN_STATE_AUTO_CONNECTING;
        }
        return 0;
    }

    bool known = is_known_mac(disc->addr.val);

    /* Strategy mode: add to results */
    add_scan_result(&disc->addr, disc->rssi);

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    uint8_t result_count = s_results.count;
    bool collecting = (s_state == SCAN_STATE_COLLECTING);
    bool waiting_user = (s_state == SCAN_STATE_WAITING_USER);
    uint8_t known_count = s_known.count;
    xSemaphoreGive(s_mutex);

    if (ble_scanner_policy_should_connect_strategy(collecting,
                                                   waiting_user,
                                                   known,
                                                   known_count,
                                                   result_count)) {
        if (collecting && s_collect_timer) {
            esp_timer_stop(s_collect_timer);
        }
        if (known) {
            ESP_LOGI(TAG, "Known device found, connecting");
        } else {
            ESP_LOGI(TAG, "Single device found (late discovery), auto-connecting");
        }
        do_connect_addr(&disc->addr);
        return 0;
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* Start scan (internal)                                                */
/* ------------------------------------------------------------------ */

static bool wait_ble_sync(void)
{
    int retries = 50;
    while (!ble_hs_is_enabled() && retries-- > 0) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    retries = 50;
    while (!ble_hs_synced() && retries-- > 0) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    if (!ble_hs_synced()) {
        ESP_LOGE(TAG, "NimBLE host not synced after 5s");
        return false;
    }
    return true;
}

static bool start_gap_scan(void)
{
    if (s_scanning) {
        ble_gap_disc_cancel();
        s_scanning = false;
    }

    struct ble_gap_disc_params disc_params = {
        .itvl = 160,
        .window = 80,
        .filter_policy = 0,
        .limited = 0,
        .passive = 0,
        .filter_duplicates = 1,
    };

    int rc = ble_gap_disc(BLE_OWN_ADDR_PUBLIC, BLE_HS_FOREVER,
                          &disc_params, ble_scanner_disc_cb, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to start scan: %d", rc);
        return false;
    }
    s_scanning = true;
    return true;
}

/* ------------------------------------------------------------------ */
/* Public API                                                           */
/* ------------------------------------------------------------------ */

void ble_scanner_start_with_strategy(const known_device_list_t *known)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(&s_known, known, sizeof(s_known));
    memset(&s_results, 0, sizeof(s_results));
    s_state = SCAN_STATE_COLLECTING;
    s_collect_retries = 0;
    xSemaphoreGive(s_mutex);

    if (!wait_ble_sync()) return;

    /* Create collect timer */
    if (!s_collect_timer) {
        const esp_timer_create_args_t args = {
            .callback = collect_timer_cb,
            .name = "scan_collect",
        };
        esp_timer_create(&args, &s_collect_timer);
    }
    esp_timer_start_once(s_collect_timer, COLLECT_WINDOW_MS * 1000);

    if (!start_gap_scan()) return;

    ESP_LOGI(TAG, "Strategy scan started (known=%d)", s_known.count);
}

void ble_scanner_start_user_selection(const known_device_list_t *known)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(&s_known, known, sizeof(s_known));
    memset(&s_results, 0, sizeof(s_results));
    s_state = SCAN_STATE_USER_SELECT;
    s_collect_retries = 0;
    xSemaphoreGive(s_mutex);

    if (s_collect_timer) {
        esp_timer_stop(s_collect_timer);
    }

    if (!wait_ble_sync()) return;
    if (!start_gap_scan()) return;

    ESP_LOGI(TAG, "User-selection scan started (known=%d)", s_known.count);
}

void ble_scanner_start(const uint8_t *mac_filter)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }

    if (mac_filter != NULL) {
        ble_client_set_mac_filter(mac_filter, true);
        s_state = SCAN_STATE_DIRECT;
    } else {
        s_state = SCAN_STATE_DIRECT;
    }

    if (!wait_ble_sync()) return;
    if (!start_gap_scan()) return;

    ESP_LOGI(TAG, "Direct scan started");
}

void ble_scanner_stop(void)
{
    if (s_scanning) {
        ble_gap_disc_cancel();
        s_scanning = false;
        ESP_LOGI(TAG, "Scanning stopped");
    }
    if (s_collect_timer) {
        esp_timer_stop(s_collect_timer);
    }
}

void ble_scanner_get_results(scan_result_list_t *out)
{
    if (!s_mutex) {
        memset(out, 0, sizeof(*out));
        return;
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    memcpy(out, &s_results, sizeof(*out));
    xSemaphoreGive(s_mutex);
}

void ble_scanner_forget_known_device(const uint8_t mac[6])
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool removed = ble_device_memory_forget(&s_known, &s_results, mac);
    s_state = SCAN_STATE_USER_SELECT;
    xSemaphoreGive(s_mutex);

    if (s_collect_timer) {
        esp_timer_stop(s_collect_timer);
    }

    ESP_LOGI(TAG, "Runtime known device forget %02X:%02X:%02X:%02X:%02X:%02X removed=%d",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], removed ? 1 : 0);
}

void ble_scanner_connect_by_mac(const uint8_t mac[6])
{
    ESP_LOGI(TAG, "User selected device %02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    ble_scanner_stop();
    do_connect(mac, BLE_ADDR_PUBLIC);
}

void ble_scanner_connect_by_addr_type(const uint8_t mac[6], uint8_t addr_type)
{
    ESP_LOGI(TAG, "User selected device %02X:%02X:%02X:%02X:%02X:%02X type=%u",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], addr_type);
    ble_scanner_stop();
    do_connect(mac, addr_type);
}

bool ble_scanner_is_waiting_user(void)
{
    return s_state == SCAN_STATE_WAITING_USER || s_state == SCAN_STATE_USER_SELECT;
}

bool ble_scanner_is_scanning(void)
{
    return s_scanning;
}
