#include "espnow_backpack.h"
#include "config_manager.h"
#include "channel_store.h"
#include "output_safety.h"
#include "output_timing.h"
#include "ble_client.h"
#include "wifi_ap.h"
#include "espnow_status.h"
#include "espnow_tx_pacer.h"
#include "espnow_tx_policy.h"
#include "espnow_tx_gate.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "esp_timer.h"
#include "sdkconfig.h"
static const char *TAG = "espnow_bp";

/* MSP command IDs */
#define MSP_ELRS_BIND             0x09u
#define MSP_ELRS_BACKPACK_SET_PTR 0x0383u

/* Timing */
#define BINDING_TIMEOUT_MS    120000u
/* RX queue for incoming BIND packets */
#define RX_QUEUE_DEPTH             10

/* Periodic status log interval (ms) */
#define STATUS_LOG_INTERVAL_MS  10000u

/* TX tick period — fixed-rate ESP-NOW send to decouple from BLE jitter
 * and avoid coexistence-induced send queue backpressure.
 * 20ms = 50Hz tick. Actual TX rate settles at ~27Hz due to ESP32-C3
 * single-core BLE+WiFi coexistence RF scheduling overhead.
 * Key win: eliminates >100ms long-tail stalls completely. */
#define TX_TICK_PERIOD_MS  20u
/* Keep only a small number of ESP-NOW packets queued.
 * The send callback releases slots as Wi-Fi completes each attempt. */
#define TX_MAX_IN_FLIGHT   2u

/* ------------------------------------------------------------------ */
/* State                                                                */
/* ------------------------------------------------------------------ */
typedef struct { uint8_t mac[6]; uint8_t data[250]; int len; } rx_packet_t;
static QueueHandle_t s_rx_queue;

static bool     s_binding_mode  = false;
static uint32_t s_binding_start = 0;
static bool     s_has_peer      = false;
static uint8_t  s_peer_mac[6];
static uint32_t s_reboot_time   = 0;   /* delayed reboot after binding */

/* Stats for periodic status log */
static uint32_t s_send_ok    = 0;
static uint32_t s_send_fail  = 0;
static uint32_t s_recv_count = 0;

/* Last successful send timestamp (ms), for state reporting */
static uint32_t s_last_send_ok_ms = 0;

/* Peer MAC formatted string for status API */
static char s_peer_mac_str[18] = "";

/* Task handle for event-driven wakeup */
static TaskHandle_t s_espnow_task_handle = NULL;

/* Periodic TX tick timer handle (50Hz) */
static esp_timer_handle_t s_tx_tick_timer = NULL;
static bool s_initialized = false;
static espnow_tx_pacer_t s_tx_pacer;
static espnow_tx_ap_probe_t s_ap_probe;

/* TX instrumentation: count send attempts and measure interval distribution.
 * Reset and reported every status log cycle. */
static uint32_t s_tx_attempt_count = 0;
static uint32_t s_last_tx_us = 0;
static uint32_t s_tx_interval_max_us = 0;
static uint32_t s_tx_interval_sum_us = 0;
static uint32_t s_tx_interval_samples = 0;
/* Bucket counts: <=25ms, 25-50ms, 50-100ms, >100ms */
static uint32_t s_tx_bucket_le25 = 0;
static uint32_t s_tx_bucket_le50 = 0;
static uint32_t s_tx_bucket_le100 = 0;
static uint32_t s_tx_bucket_gt100 = 0;
static uint32_t s_tx_backpressure_skip = 0;
static uint32_t s_send_api_reject = 0;

static void create_espnow_task(TaskFunction_t task_func,
                               const char *name,
                               uint32_t stack_depth,
                               void *arg,
                               UBaseType_t priority,
                               TaskHandle_t *handle)
{
#if CONFIG_FREERTOS_NUMBER_OF_CORES > 1
    xTaskCreatePinnedToCore(task_func, name, stack_depth, arg, priority, handle, 1);
#else
    xTaskCreate(task_func, name, stack_depth, arg, priority, handle);
#endif
}


/* ------------------------------------------------------------------ */
/* µs (1000-2000) -> CRSF 11-bit (172-1811) mapping                    */
/* Input:  PWM microseconds, range 1000-2000, centre 1500              */
/* Output: CRSF 11-bit value, range 172-1811, centre 992               */
/* Formula: crsf = (us - 1000) * (1811 - 172) / (2000 - 1000) + 172   */
/* ------------------------------------------------------------------ */
static inline uint16_t trainer_to_crsf(uint16_t us)
{
    /* clamp to valid µs range */
    if (us < 1000u) us = 1000u;
    if (us > 2000u) us = 2000u;
    return (uint16_t)((uint32_t)(us - 1000u) * (1811u - 172u) / (2000u - 1000u) + 172u);
}

/* ------------------------------------------------------------------ */
/* Build and send MSP_ELRS_BACKPACK_SET_PTR via ESP-NOW                 */
/*                                                                      */
/* SET_PTR payload (6 bytes, little-endian int16):                      */
/*   [0..1] pan   (yaw)                                                 */
/*   [2..3] roll                                                        */
/*   [4..5] tilt  (pitch)                                               */
/*                                                                      */
/* Trainer channel mapping (default, channel numbers 1-based):          */
/*   ch[0] = Tilt  (channel 1)                                          */
/*   ch[1] = Roll  (channel 2)                                          */
/*   ch[2] = Pan   (channel 3)                                          */
/* ------------------------------------------------------------------ */
static void send_head_tracking(const uint16_t ch[HT_NUM_CHANNELS])
{
    if (!s_has_peer || s_binding_mode) return;

    /* Map trainer 12-bit values to CRSF 1000-2000 */
    uint16_t tilt = trainer_to_crsf(ch[0]);
    uint16_t roll = trainer_to_crsf(ch[1]);
    uint16_t pan  = trainer_to_crsf(ch[2]);

    /* MSP V2 frame:
     *   '$' 'X' '<' flag(0) func_lo func_hi size_lo size_hi payload[6] crc
     * CRC8 DVB-S2 covers: flag + func_lo + func_hi + size_lo + size_hi + payload
     */
    uint8_t frame[14];
    frame[0] = '$';
    frame[1] = 'X';
    frame[2] = '<';
    frame[3] = 0x00;                          /* flag */
    frame[4] = (uint8_t)(MSP_ELRS_BACKPACK_SET_PTR & 0xFF);   /* func lo */
    frame[5] = (uint8_t)(MSP_ELRS_BACKPACK_SET_PTR >> 8);     /* func hi */
    frame[6] = 6;                             /* size lo */
    frame[7] = 0;                             /* size hi */
    /* payload: pan, roll, tilt (each little-endian int16) */
    frame[8]  = (uint8_t)(pan  & 0xFF);
    frame[9]  = (uint8_t)(pan  >> 8);
    frame[10] = (uint8_t)(roll & 0xFF);
    frame[11] = (uint8_t)(roll >> 8);
    frame[12] = (uint8_t)(tilt & 0xFF);
    frame[13] = (uint8_t)(tilt >> 8);

    /* CRC8 DVB-S2 over bytes 3..13 (flag through last payload byte) */
    uint8_t crc = 0;
    for (int i = 3; i <= 13; i++) {
        crc ^= frame[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0xD5u) : (uint8_t)(crc << 1);
    }

    /* Append CRC and send (total 15 bytes) */
    uint8_t buf[15];
    memcpy(buf, frame, 14);
    buf[14] = crc;

    if (!espnow_tx_pacer_try_send(&s_tx_pacer)) {
        s_tx_backpressure_skip++;
        return;
    }

    /* esp_now_send returns immediately; actual result comes via send callback.
     * If the callback is delayed by BLE+Wi-Fi coexistence or by an offline peer,
     * the pacer above skips ticks instead of filling the ESP-NOW TX queue. */
    esp_err_t err = esp_now_send(s_peer_mac, buf, sizeof(buf));
    if (err != ESP_OK) {
        espnow_tx_pacer_on_enqueue_failed(&s_tx_pacer);
        /* Count API-level rejections separately; on_send counts MAC-layer fails */
        s_send_fail++;
        s_send_api_reject++;
        if (err != ESP_ERR_ESPNOW_NO_MEM || (s_send_api_reject % 25u) == 1u) {
            ESP_LOGW(TAG, "send API err (%lu api/%lu total): %s",
                     (unsigned long)s_send_api_reject,
                     (unsigned long)s_send_fail,
                     esp_err_to_name(err));
        }
    } else {
        s_tx_attempt_count++;
        /* Measure TX interval for instrumentation */
        uint32_t now_us = (uint32_t)esp_timer_get_time();
        if (s_last_tx_us != 0) {
            uint32_t interval_us = now_us - s_last_tx_us;
            s_tx_interval_sum_us += interval_us;
            s_tx_interval_samples++;
            if (interval_us > s_tx_interval_max_us)
                s_tx_interval_max_us = interval_us;
            /* Bucket distribution */
            uint32_t interval_ms = interval_us / 1000u;
            if (interval_ms <= 25)       s_tx_bucket_le25++;
            else if (interval_ms <= 50)  s_tx_bucket_le50++;
            else if (interval_ms <= 100) s_tx_bucket_le100++;
            else                         s_tx_bucket_gt100++;
        }
        s_last_tx_us = now_us;
        /* Log raw channel values (same coordinate as BLE input) for jitter analysis */
        ESP_LOGD(TAG, "TX t=%lu ch1=%d ch2=%d ch3=%d",
                 (unsigned long)(xTaskGetTickCount() * portTICK_PERIOD_MS),
                 ch[0], ch[1], ch[2]);
    }
}

/* ------------------------------------------------------------------ */
/* ESP-NOW send callback – called after each packet transmission        */
/* status == SUCCESS means the peer ACKed at MAC layer                  */
/* ------------------------------------------------------------------ */
static void on_send(const esp_now_send_info_t *tx_info, esp_now_send_status_t status)
{
    (void)tx_info;
    espnow_tx_pacer_on_done(&s_tx_pacer);
    if (status == ESP_NOW_SEND_SUCCESS) {
        s_send_ok++;
        s_last_send_ok_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    } else {
        s_send_fail++;
    }
}

/* ------------------------------------------------------------------ */
/* Minimal MSP V2 parser - only needed to receive BIND packets          */
/* ------------------------------------------------------------------ */
typedef enum {
    S_IDLE, S_DOLLAR, S_X, S_TYPE,
    S_FLAG, S_FUNC_LO, S_FUNC_HI,
    S_SIZE_LO, S_PAYLOAD, S_CRC
} msp_state_t;

typedef struct {
    msp_state_t state;
    uint8_t  flag;
    uint16_t function;
    uint16_t size;
    uint16_t pos;
    uint8_t  payload[250];
    uint8_t  crc_acc;
} msp_ctx_t;

static uint8_t crc8_dvb(uint8_t crc, uint8_t b)
{
    crc ^= b;
    for (int i = 0; i < 8; i++)
        crc = (crc & 0x80u) ? (uint8_t)((crc << 1) ^ 0xD5u) : (uint8_t)(crc << 1);
    return crc;
}

static bool msp_feed(msp_ctx_t *c, uint8_t b)
{
    switch (c->state) {
    case S_IDLE:    if (b == '$') c->state = S_DOLLAR;                                         break;
    case S_DOLLAR:  c->state = (b == 'X') ? S_X    : S_IDLE;                                  break;
    case S_X:       c->state = (b == '<') ? S_TYPE  : S_IDLE;                                 break;
    case S_TYPE:    c->flag = b; c->crc_acc = crc8_dvb(0, b);   c->state = S_FLAG;            break;
    case S_FLAG:    c->function  = b;              c->crc_acc = crc8_dvb(c->crc_acc, b); c->state = S_FUNC_LO; break;
    case S_FUNC_LO: c->function |= (uint16_t)b<<8; c->crc_acc = crc8_dvb(c->crc_acc, b); c->state = S_FUNC_HI; break;
    case S_FUNC_HI: c->size  = b;                  c->crc_acc = crc8_dvb(c->crc_acc, b); c->state = S_SIZE_LO; break;
    case S_SIZE_LO:
        c->size |= (uint16_t)b << 8;
        c->crc_acc = crc8_dvb(c->crc_acc, b);
        c->pos = 0;
        c->state = (c->size > 0) ? S_PAYLOAD : S_CRC;
        break;
    case S_PAYLOAD:
        if (c->pos < sizeof(c->payload)) c->payload[c->pos] = b;
        c->crc_acc = crc8_dvb(c->crc_acc, b);
        c->pos++;
        if (c->pos >= c->size) c->state = S_CRC;
        break;
    case S_CRC: {
        bool ok = (b == c->crc_acc);
        c->state = S_IDLE;
        return ok;
    }
    default: c->state = S_IDLE; break;
    }
    return false;
}

/* ------------------------------------------------------------------ */
/* Handle received BIND packet                                          */
/* ------------------------------------------------------------------ */
static void handle_bind(const uint8_t *payload)
{
    uint8_t uid[6];
    memcpy(uid, payload, 6);
    uid[0] &= ~0x01u;   /* ensure unicast */

    ESP_LOGI(TAG, "Bind OK: %02X:%02X:%02X:%02X:%02X:%02X",
             uid[0],uid[1],uid[2],uid[3],uid[4],uid[5]);

    config_manager_save_peer_mac(uid);

    s_binding_mode = false;
    memcpy(s_peer_mac, uid, 6);
    s_has_peer = true;
    snprintf(s_peer_mac_str, sizeof(s_peer_mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
             uid[0], uid[1], uid[2], uid[3], uid[4], uid[5]);

    /* Delayed reboot: let task loop drain queue first */
    s_reboot_time = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS) + 200u;
    ESP_LOGI(TAG, "Rebooting in 200ms...");
}

/* ------------------------------------------------------------------ */
/* Process one queued RX packet (only BIND matters here)               */
/* ------------------------------------------------------------------ */
static void process_rx(const rx_packet_t *pkt)
{
    /* In running mode, only accept from paired peer */
    if (!s_binding_mode && s_has_peer)
        if (memcmp(pkt->mac, s_peer_mac, 6) != 0) return;

    msp_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    for (int i = 0; i < pkt->len; i++) {
        if (msp_feed(&ctx, pkt->data[i])) {
            if (ctx.function == MSP_ELRS_BIND && s_binding_mode && ctx.size >= 6) {
                handle_bind(ctx.payload);
            } else if (ctx.function == MSP_ELRS_BIND && !s_binding_mode) {
                ESP_LOGW(TAG, "BIND received but not in binding mode, ignored");
            } else {
                ESP_LOGD(TAG, "RX MSP func=0x%04X size=%d (ignored)", ctx.function, ctx.size);
            }
            memset(&ctx, 0, sizeof(ctx));
        }
    }
}

/* ------------------------------------------------------------------ */
/* ESP-NOW receive callback                                             */
/* ------------------------------------------------------------------ */
static void on_recv(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (!info || !data || len <= 0 || len > 250) return;
    /* Pre-filter: in running mode only accept from peer */
    if (!s_binding_mode && s_has_peer) {
        if (memcmp(info->src_addr, s_peer_mac, 6) != 0) {
            ESP_LOGD(TAG, "RX ignored from %02X:%02X:%02X:%02X:%02X:%02X (not peer)",
                     info->src_addr[0], info->src_addr[1], info->src_addr[2],
                     info->src_addr[3], info->src_addr[4], info->src_addr[5]);
            return;
        }
    }

    ESP_LOGD(TAG, "RX %d bytes from %02X:%02X:%02X:%02X:%02X:%02X%s",
             len,
             info->src_addr[0], info->src_addr[1], info->src_addr[2],
             info->src_addr[3], info->src_addr[4], info->src_addr[5],
             s_binding_mode ? " [binding]" : "");

    s_recv_count++;
    rx_packet_t pkt;
    memcpy(pkt.mac, info->src_addr, 6);
    memcpy(pkt.data, data, (size_t)len);
    pkt.len = len;
    if (xQueueSendFromISR(s_rx_queue, &pkt, NULL) != pdTRUE) {
        ESP_LOGW(TAG, "RX queue full, packet dropped");
    }
}

/* ------------------------------------------------------------------ */
/* TX tick timer callback — fires every TX_TICK_PERIOD_MS.             */
/* Wakes espnow_task on a fixed cadence, decoupled from BLE jitter.    */
/* ------------------------------------------------------------------ */
static void tx_tick_cb(void *arg)
{
    (void)arg;
    if (s_espnow_task_handle) {
        xTaskNotifyGive(s_espnow_task_handle);
    }
}

/* ------------------------------------------------------------------ */
/* Background task — fixed-rate TX driven by tx_tick_cb (50Hz).        */
/* Falls back to 50ms timeout so state machine still runs if timer     */
/* fails for any reason.                                                */
/* ------------------------------------------------------------------ */
static void espnow_task(void *arg)
{
    (void)arg;

    /* Remove this task from the Task WDT.
     * On single-core ESP32-C3 with BLE+WiFi coexistence, the NimBLE host task
     * runs at very high priority and legitimately starves IDLE for extended
     * periods. The WDT fires on IDLE, but espnow_task happens to be the
     * "current" task at that moment. Unsubscribing here silences the false
     * positive without masking real hangs in other tasks. */
#if CONFIG_FREERTOS_NUMBER_OF_CORES == 1
    esp_task_wdt_delete(NULL);
#endif

    rx_packet_t pkt;
    uint32_t last_status_ms = 0;
    uint32_t last_ble_count = 0;

    while (1) {
        /* Block until tx_tick_cb fires (every 20ms) or 50ms fallback timeout. */
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(50));

        /* Drain RX queue (non-blocking) */
        while (xQueueReceive(s_rx_queue, &pkt, 0) == pdTRUE)
            process_rx(&pkt);

        uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);

        /* Send latest channel data at fixed rate.
         * A GAP connection is not enough; wait until GATT notifications are
         * subscribed so ESP-NOW traffic cannot starve BLE bring-up. */
        bool ble_ready = ble_client_is_ready();
        if (espnow_tx_gate_can_send(s_has_peer, s_binding_mode, ble_ready)) {
            bool config_ap_enabled = wifi_ap_is_config_ap_enabled();
            bool link_recent_ok = espnow_tx_policy_link_recent_ok(now_ms, s_last_send_ok_ms);
            bool should_send = espnow_tx_policy_should_send(now_ms, config_ap_enabled,
                                                            link_recent_ok, &s_ap_probe);
            if (!should_send) {
                s_tx_backpressure_skip++;
            } else {
                uint16_t channels[HT_NUM_CHANNELS];
                bool has_data = false;
                int64_t age_us = 0;
                channel_store_get_snapshot(channels, HT_NUM_CHANNELS, &has_data, &age_us);
                output_safety_apply(channels, HT_NUM_CHANNELS, has_data, age_us,
                                    OUTPUT_STALE_TIMEOUT_US, OUTPUT_FAILSAFE_TIMEOUT_US);
                send_head_tracking(channels);
            }
        }

        /* Delayed reboot after binding */
        if (s_reboot_time != 0 && now_ms >= s_reboot_time) {
            if (uxQueueMessagesWaiting(s_rx_queue) == 0) {
                ESP_LOGI(TAG, "Rebooting");
                esp_restart();
            }
        }

        /* Binding timeout */
        if (s_binding_mode && (now_ms - s_binding_start) > BINDING_TIMEOUT_MS) {
            ESP_LOGI(TAG, "Binding timeout");
            s_binding_mode = false;
        }

        /* Periodic status log (every 10s) with TX interval instrumentation */
        if (now_ms - last_status_ms >= STATUS_LOG_INTERVAL_MS) {
            uint32_t ble_count = channel_store_get_update_count();
            uint32_t ble_hz = (ble_count - last_ble_count) * 1000u / STATUS_LOG_INTERVAL_MS;
            last_ble_count = ble_count;
            last_status_ms = now_ms;
            if (s_binding_mode) {
                uint32_t remaining = (BINDING_TIMEOUT_MS - (now_ms - s_binding_start)) / 1000u;
                ESP_LOGI(TAG, "[status] BINDING MODE – waiting for BIND packet (%lus remaining)",
                         (unsigned long)remaining);
            } else if (s_has_peer) {
                bool stale = channel_store_is_stale(OUTPUT_STALE_TIMEOUT_US);
                uint32_t avg_ms = 0;
                if (s_tx_interval_samples > 0)
                    avg_ms = (s_tx_interval_sum_us / s_tx_interval_samples) / 1000u;
                bool ble_status_ready = ble_client_is_ready();
                ESP_LOGI(TAG, "[status] peer=%02X:%02X:%02X:%02X:%02X:%02X"
                         " | ap=%s ble=%s | ok=%lu fail=%lu | ble_rx=%luHz data=%s"
                         " | tx: n=%lu skip=%lu in_flight=%u avg=%lums max=%lums [≤25:%lu ≤50:%lu ≤100:%lu >100:%lu]",
                         s_peer_mac[0], s_peer_mac[1], s_peer_mac[2],
                         s_peer_mac[3], s_peer_mac[4], s_peer_mac[5],
                         wifi_ap_is_config_ap_enabled() ? "open" : "closed",
                         ble_status_ready ? "ready" : "setup",
                         (unsigned long)s_send_ok,
                         (unsigned long)s_send_fail,
                         (unsigned long)ble_hz,
                         stale ? "STALE" : "ok",
                         (unsigned long)s_tx_attempt_count,
                         (unsigned long)s_tx_backpressure_skip,
                         (unsigned)espnow_tx_pacer_in_flight(&s_tx_pacer),
                         (unsigned long)avg_ms,
                         (unsigned long)(s_tx_interval_max_us / 1000u),
                         (unsigned long)s_tx_bucket_le25,
                         (unsigned long)s_tx_bucket_le50,
                         (unsigned long)s_tx_bucket_le100,
                         (unsigned long)s_tx_bucket_gt100);
                /* Reset instrumentation counters for next window */
                s_tx_attempt_count = 0;
                s_tx_interval_max_us = 0;
                s_tx_interval_sum_us = 0;
                s_tx_interval_samples = 0;
                s_tx_bucket_le25 = 0;
                s_tx_bucket_le50 = 0;
                s_tx_bucket_le100 = 0;
                s_tx_bucket_gt100 = 0;
                s_tx_backpressure_skip = 0;
            } else {
                ESP_LOGW(TAG, "[status] %s | ble_rx=%luHz",
                         espnow_status_no_peer_hint(wifi_ap_is_config_ap_enabled()),
                         (unsigned long)ble_hz);
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Public init                                                          */
/* ------------------------------------------------------------------ */
bool espnow_backpack_start_binding(void)
{
    if (!s_initialized) {
        return false;
    }

    s_binding_mode = true;
    s_binding_start = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    s_reboot_time = 0;
    ESP_LOGI(TAG, "Entering binding mode");
    return true;
}

void espnow_backpack_init(bool start_binding)
{
    s_binding_mode = false;
    espnow_tx_pacer_init(&s_tx_pacer, TX_MAX_IN_FLIGHT);
    espnow_tx_ap_probe_init(&s_ap_probe);

    /* Load paired peer MAC */
    uint8_t peer[6];
    if (config_manager_load_peer_mac(peer)) {
        memcpy(s_peer_mac, peer, 6);
        s_has_peer = true;
        snprintf(s_peer_mac_str, sizeof(s_peer_mac_str), "%02X:%02X:%02X:%02X:%02X:%02X",
                 peer[0], peer[1], peer[2], peer[3], peer[4], peer[5]);
        ESP_LOGI(TAG, "Peer: %s", s_peer_mac_str);
    } else {
        ESP_LOGI(TAG, "No peer paired");
    }

    s_rx_queue = xQueueCreate(RX_QUEUE_DEPTH, sizeof(rx_packet_t));
    assert(s_rx_queue != NULL);

    ESP_ERROR_CHECK(esp_now_init());

    /* Register peer for sending (required by esp_now_send) */
    esp_now_peer_info_t peer_info;
    memset(&peer_info, 0, sizeof(peer_info));
    peer_info.channel = ESPNOW_WIFI_CHANNEL;
    peer_info.encrypt = false;
    if (s_has_peer) {
        memcpy(peer_info.peer_addr, s_peer_mac, 6);
        esp_err_t err = esp_now_add_peer(&peer_info);
        if (err != ESP_OK)
            ESP_LOGW(TAG, "add_peer: %s", esp_err_to_name(err));
    }
    /* In binding mode no peer to add yet; recv callback fires for all senders */

    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_recv));
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_send));
    s_initialized = true;
    if (start_binding) {
        espnow_backpack_start_binding();
    }
    create_espnow_task(espnow_task, "espnow_task", 4096, NULL, 3, &s_espnow_task_handle);

    /* Start fixed-rate TX tick timer (50Hz) — decouples send cadence from BLE jitter */
    const esp_timer_create_args_t tick_args = {
        .callback = tx_tick_cb,
        .name = "espnow_tick",
    };
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &s_tx_tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(s_tx_tick_timer, TX_TICK_PERIOD_MS * 1000u));

    ESP_LOGI(TAG, "ESP-NOW ready (%luHz tick) - %s",
             (unsigned long)(1000u / TX_TICK_PERIOD_MS),
             s_binding_mode ? "BINDING MODE" : (s_has_peer ? "running" : "no peer"));
}

bool espnow_backpack_is_binding(void) { return s_binding_mode; }

espnow_state_t espnow_backpack_get_state(void)
{
    if (!s_has_peer)        return ESPNOW_STATE_NO_PEER;
    if (s_binding_mode)     return ESPNOW_STATE_BINDING;
    /* Consider "sending" if we had a successful send in the last 3 seconds */
    uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    if (s_last_send_ok_ms != 0 && (now_ms - s_last_send_ok_ms) < 3000u)
        return ESPNOW_STATE_SENDING;
    return ESPNOW_STATE_SEND_FAIL;
}

const char *espnow_backpack_get_peer_str(void)
{
    return s_peer_mac_str;
}
