#include "ble_client.h"
#include "ble_scanner.h"
#include "frame_decoder.h"
#include "channel_store.h"
#include "config_manager.h"
#include "ble_connect_gate.h"
#include "ble_gatt_helpers.h"

#include <string.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_uuid.h"

static const char *TAG = "ble_client";

/* UUIDs */
#define SVC_UUID_FFF0       0xFFF0
#define CHR_UUID_FFF6       0xFFF6  /* Channel data notifications */
#define CHR_UUID_AFF1       0xAFF1  /* Override mask notifications */
#define CHR_UUID_AFF2       0xAFF2  /* Button write */

/* Connection parameters: 7.5ms–15ms interval */
#define CONN_ITVL_MIN       6       /* 6 × 1.25ms = 7.5ms */
#define CONN_ITVL_MAX       12      /* 12 × 1.25ms = 15ms */
#define CONN_LATENCY        0
#define CONN_TIMEOUT        100     /* 1000ms supervision timeout (100 × 10ms) */

/* Reconnect delay */
#define RECONNECT_DELAY_MS  1000

/* Discovery state machine */
typedef enum {
    DISC_STATE_IDLE,
    DISC_STATE_SVCS,
    DISC_STATE_CHRS,
    DISC_STATE_DSCS_FFF6,
    DISC_STATE_DSCS_AFF1,
    DISC_STATE_DONE
} disc_state_t;

/* Module state */
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static bool s_connected = false;
static bool s_ready = false;
static ble_connect_gate_t s_connect_gate;
static disc_state_t s_disc_state = DISC_STATE_IDLE;

/* Service handle range */
static uint16_t s_svc_start_handle = 0;
static uint16_t s_svc_end_handle = 0;

/* Characteristic value handles */
static uint16_t s_chr_fff6_val_handle = 0;
static uint16_t s_chr_aff1_val_handle = 0;
static uint16_t s_chr_aff2_val_handle = 0;
static bool s_chr_fff6_cccd_found = false;
static bool s_chr_aff1_cccd_found = false;
static uint16_t s_chr_fff6_subscribe_handles[2];
static size_t s_chr_fff6_subscribe_handle_count = 0;

/* Frame decoder instance */
static frame_decoder_t s_frame_decoder;

/* MAC filter saved for reconnect */
static uint8_t s_saved_mac_filter[6];
static bool s_saved_mac_filter_set = false;
static bool s_auto_remember_enabled = true;
static bool s_user_selection_scan_after_disconnect = false;

/* Reconnect timer */
static esp_timer_handle_t s_reconnect_timer = NULL;

/* Forward declarations */
static int ble_client_gap_event(struct ble_gap_event *event, void *arg);
static void ble_client_on_sync(void);
static void ble_client_on_reset(int reason);
static void ble_host_task(void *param);
static void reconnect_timer_cb(void *arg);
static int discover_services(void);
static int discover_characteristics(void);
static int discover_descriptors_fff6(void);
static int discover_descriptors_aff1(void);
static int subscribe_to_chr(uint16_t cccd_handle, bool marks_data_ready);
static void reset_gatt_state(void);
static void remember_fff6_subscribe_handle(uint16_t handle);
static bool is_fff6_subscribe_handle(uint16_t handle);

/* ─── NimBLE host callbacks ─── */

static void ble_client_on_sync(void)
{
    ESP_LOGI(TAG, "NimBLE host synced");
    /* Scanner will be started externally after init */
}

static void ble_client_on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE host reset: %d", reason);
    s_connected = false;
    s_ready = false;
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    ble_connect_gate_mark_idle(&s_connect_gate);
}

static void ble_host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/* ─── Reconnect timer ─── */

static void reconnect_timer_cb(void *arg)
{
    ESP_LOGI(TAG, "Reconnecting: restarting scan");
    if (s_user_selection_scan_after_disconnect) {
        known_device_list_t known;
        s_user_selection_scan_after_disconnect = false;
        config_manager_load_known_devices(&known);
        ble_scanner_start_user_selection(&known);
        return;
    }

    if (s_saved_mac_filter_set) {
        ble_scanner_start(s_saved_mac_filter);
    } else {
        ble_scanner_start(NULL);
    }
}

/* ─── GAP event handler ─── */

static int ble_client_gap_event(struct ble_gap_event *event, void *arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0) {
            s_conn_handle = event->connect.conn_handle;
            s_connected = true;
            s_ready = false;
            ble_connect_gate_mark_connected(&s_connect_gate);
            ESP_LOGI(TAG, "Connected, handle=%d", s_conn_handle);

            /* Remember this device for auto-reconnect */
            struct ble_gap_conn_desc desc;
            if (s_auto_remember_enabled && ble_gap_conn_find(s_conn_handle, &desc) == 0) {
                config_manager_add_known_device(desc.peer_id_addr.val);
            }

            /* Request preferred connection parameters */
            struct ble_gap_upd_params params = {
                .itvl_min = CONN_ITVL_MIN,
                .itvl_max = CONN_ITVL_MAX,
                .latency = CONN_LATENCY,
                .supervision_timeout = CONN_TIMEOUT,
                .min_ce_len = 0,
                .max_ce_len = 0,
            };
            ble_gap_update_params(s_conn_handle, &params);

            /* Start service discovery */
            discover_services();
        } else {
            ESP_LOGW(TAG, "Connection failed: %d", event->connect.status);
            s_connected = false;
            s_ready = false;
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            ble_connect_gate_mark_idle(&s_connect_gate);
            /* Restart scan after delay */
            esp_timer_start_once(s_reconnect_timer, RECONNECT_DELAY_MS * 1000);
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "Disconnected, reason=%d", event->disconnect.reason);
        s_connected = false;
        s_ready = false;
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_disc_state = DISC_STATE_IDLE;
        ble_connect_gate_mark_idle(&s_connect_gate);
        /* Restart scan after delay */
        esp_timer_start_once(s_reconnect_timer, RECONNECT_DELAY_MS * 1000);
        break;

    case BLE_GAP_EVENT_NOTIFY_RX:
        ESP_LOGD(TAG, "NOTIFY_RX: handle=%d, len=%d",
                 event->notify_rx.attr_handle,
                 OS_MBUF_PKTLEN(event->notify_rx.om));
        if (event->notify_rx.attr_handle == s_chr_fff6_val_handle) {
            /* Channel data — feed bytes to frame decoder */
            const uint8_t *data = OS_MBUF_DATA(event->notify_rx.om, uint8_t *);
            uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
            ESP_LOGD(TAG, "FFF6 notify: %d bytes", len);
            for (uint16_t i = 0; i < len; i++) {
                frame_decoder_process_byte(&s_frame_decoder, data[i]);
            }
        } else if (event->notify_rx.attr_handle == s_chr_aff1_val_handle) {
            /* Override mask — expect 2 bytes (uint16_t) */
            uint16_t mask = 0;
            uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
            ESP_LOGD(TAG, "AFF1 notify: %d bytes", len);
            if (len >= 2) {
                const uint8_t *data = OS_MBUF_DATA(event->notify_rx.om, uint8_t *);
                memcpy(&mask, data, sizeof(mask));
                channel_store_set_override_mask(mask);
            }
        } else {
            ESP_LOGI(TAG, "Unknown notify: handle=%d", event->notify_rx.attr_handle);
        }
        break;

    default:
        ESP_LOGD(TAG, "GAP event: type=%d", event->type);
        break;
    }

    return 0;
}

/* ─── GATT discovery callbacks ─── */

static int on_svc_disc(uint16_t conn_handle, const struct ble_gatt_error *error,
                       const struct ble_gatt_svc *service, void *arg)
{
    if (error->status == 0) {
        /* Check if this is the 0xFFF0 service (may be reported as 16-bit or 128-bit) */
        bool match = false;

        /* Try 16-bit comparison */
        ble_uuid16_t target16 = BLE_UUID16_INIT(SVC_UUID_FFF0);
        if (ble_uuid_cmp(&service->uuid.u, &target16.u) == 0) {
            match = true;
        }

        /* Try 128-bit comparison (Bluetooth Base UUID with 0xFFF0) */
        if (!match) {
            ble_uuid128_t target128 = BLE_UUID128_INIT(
                0xfb, 0x34, 0x9b, 0x5f, 0x80, 0x00, 0x00, 0x80,
                0x00, 0x10, 0x00, 0x00, 0xf0, 0xff, 0x00, 0x00);
            if (ble_uuid_cmp(&service->uuid.u, &target128.u) == 0) {
                match = true;
            }
        }

        /* Also check by extracting UUID16 from any format */
        if (!match && service->uuid.u.type == BLE_UUID_TYPE_128) {
            /* The standard Bluetooth Base UUID has 0xFFF0 at bytes 12-13 (little-endian) */
            const uint8_t *u128 = BLE_UUID128(&service->uuid.u)->value;
            uint16_t short_uuid = u128[12] | (u128[13] << 8);
            if (short_uuid == SVC_UUID_FFF0) {
                match = true;
            }
        }

        if (match) {
            s_svc_start_handle = service->start_handle;
            s_svc_end_handle = service->end_handle;
            ESP_LOGI(TAG, "Found service 0xFFF0 [%d-%d]",
                     s_svc_start_handle, s_svc_end_handle);
        } else {
            /* Log what we found for debugging */
            char uuid_str[40];
            ble_uuid_to_str(&service->uuid.u, uuid_str);
            ESP_LOGD(TAG, "Skipping service: %s", uuid_str);
        }
    } else if (error->status == BLE_HS_EDONE) {
        /* Service discovery complete */
        if (s_svc_start_handle != 0) {
            discover_characteristics();
        } else {
            ESP_LOGW(TAG, "Service 0xFFF0 not found, disconnecting");
            ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
    } else {
        ESP_LOGE(TAG, "Service discovery error: %d", error->status);
    }

    return 0;
}

static int on_chr_disc(uint16_t conn_handle, const struct ble_gatt_error *error,
                       const struct ble_gatt_chr *chr, void *arg)
{
    if (error->status == 0) {
        uint16_t uuid16 = ble_uuid_u16(&chr->uuid.u);
        switch (uuid16) {
        case CHR_UUID_FFF6:
            s_chr_fff6_val_handle = chr->val_handle;
            ESP_LOGI(TAG, "Found chr 0xFFF6, val_handle=%d", s_chr_fff6_val_handle);
            break;
        case CHR_UUID_AFF1:
            s_chr_aff1_val_handle = chr->val_handle;
            ESP_LOGI(TAG, "Found chr 0xAFF1, val_handle=%d", s_chr_aff1_val_handle);
            break;
        case CHR_UUID_AFF2:
            s_chr_aff2_val_handle = chr->val_handle;
            ESP_LOGI(TAG, "Found chr 0xAFF2, val_handle=%d", s_chr_aff2_val_handle);
            break;
        default:
            break;
        }
    } else if (error->status == BLE_HS_EDONE) {
        /* Characteristic discovery complete — start descriptor discovery for FFF6 */
        if (s_chr_fff6_val_handle != 0) {
            discover_descriptors_fff6();
        } else {
            ESP_LOGW(TAG, "Characteristic 0xFFF6 not found");
        }
    } else {
        ESP_LOGE(TAG, "Characteristic discovery error: %d", error->status);
    }

    return 0;
}

static int on_dsc_disc_fff6(uint16_t conn_handle, const struct ble_gatt_error *error,
                            uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc, void *arg)
{
    if (error->status == 0) {
        /* Look for CCCD (0x2902) */
        ble_uuid16_t cccd_uuid = BLE_UUID16_INIT(BLE_GATT_DSC_CLT_CFG_UUID16);
        if (ble_uuid_cmp(&dsc->uuid.u, &cccd_uuid.u) == 0) {
            ESP_LOGI(TAG, "Found CCCD for 0xFFF6, handle=%d", dsc->handle);
            s_chr_fff6_cccd_found = true;
            subscribe_to_chr(dsc->handle, true);
        } else {
            char uuid_str[40];
            ble_uuid_to_str(&dsc->uuid.u, uuid_str);
            ESP_LOGI(TAG, "FFF6 dsc: %s handle=%d", uuid_str, dsc->handle);
        }
    } else if (error->status == BLE_HS_EDONE) {
        if (!s_chr_fff6_cccd_found) {
            uint16_t candidates[2];
            uint16_t descriptor_end = ble_gatt_descriptor_end_before_next_value(
                s_svc_end_handle, s_chr_aff1_val_handle);
            size_t count = ble_gatt_cccd_fallback_candidates(
                s_chr_fff6_val_handle, descriptor_end, candidates, 2);
            ESP_LOGW(TAG, "FFF6 CCCD not discovered, trying %u fallback handle(s)",
                     (unsigned)count);
            for (size_t i = 0; i < count; i++) {
                subscribe_to_chr(candidates[i], true);
            }
        }
        
        if (s_chr_aff1_val_handle != 0) {
            discover_descriptors_aff1();
        } else {
            s_disc_state = DISC_STATE_DONE;
            ESP_LOGI(TAG, "Discovery complete (no AFF1)");
        }
    } else {
        ESP_LOGE(TAG, "Descriptor discovery (FFF6) error: %d", error->status);
    }

    return 0;
}

static int on_dsc_disc_aff1(uint16_t conn_handle, const struct ble_gatt_error *error,
                            uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc, void *arg)
{
    if (error->status == 0) {
        ble_uuid16_t cccd_uuid = BLE_UUID16_INIT(BLE_GATT_DSC_CLT_CFG_UUID16);
        if (ble_uuid_cmp(&dsc->uuid.u, &cccd_uuid.u) == 0) {
            ESP_LOGI(TAG, "Found CCCD for 0xAFF1, handle=%d", dsc->handle);
            s_chr_aff1_cccd_found = true;
            subscribe_to_chr(dsc->handle, false);
        } else {
            char uuid_str[40];
            ble_uuid_to_str(&dsc->uuid.u, uuid_str);
            ESP_LOGI(TAG, "AFF1 dsc: %s handle=%d", uuid_str, dsc->handle);
        }
    } else if (error->status == BLE_HS_EDONE) {
        if (s_chr_aff1_val_handle != 0 && !s_chr_aff1_cccd_found) {
            uint16_t candidates[2];
            uint16_t descriptor_end = ble_gatt_descriptor_end_before_next_value(
                s_svc_end_handle, s_chr_aff2_val_handle);
            size_t count = ble_gatt_cccd_fallback_candidates(
                s_chr_aff1_val_handle, descriptor_end, candidates, 2);
            ESP_LOGW(TAG, "AFF1 CCCD not discovered, trying %u fallback handle(s)",
                     (unsigned)count);
            for (size_t i = 0; i < count; i++) {
                subscribe_to_chr(candidates[i], false);
            }
        }
        s_disc_state = DISC_STATE_DONE;
        ESP_LOGI(TAG, "Discovery complete");
    } else {
        ESP_LOGE(TAG, "Descriptor discovery (AFF1) error: %d", error->status);
    }

    return 0;
}

static int on_write_complete(uint16_t conn_handle, const struct ble_gatt_error *error,
                             struct ble_gatt_attr *attr, void *arg)
{
    uint16_t handle = attr ? attr->handle : 0;
    if (error->status != 0) {
        ESP_LOGE(TAG, "CCCD write FAILED: handle=%d, status=0x%02x%s",
                 handle, error->status,
                 error->status == 0x01 ? " (INVALID_HANDLE)" :
                 error->status == 0x03 ? " (WRITE_NOT_PERMITTED)" :
                 error->status == 0x05 ? " (INSUFF_AUTHN)" : "");
    } else {
        ESP_LOGI(TAG, "CCCD subscribe OK: handle=%d", handle);
        if (is_fff6_subscribe_handle(handle) && !s_ready) {
            s_ready = true;
            ESP_LOGI(TAG, "BLE data path ready");
        }
    }
    return 0;
}

/* ─── Discovery helpers ─── */

static void reset_gatt_state(void)
{
    s_ready = false;
    s_svc_start_handle = 0;
    s_svc_end_handle = 0;
    s_chr_fff6_val_handle = 0;
    s_chr_aff1_val_handle = 0;
    s_chr_aff2_val_handle = 0;
    s_chr_fff6_cccd_found = false;
    s_chr_aff1_cccd_found = false;
    memset(s_chr_fff6_subscribe_handles, 0, sizeof(s_chr_fff6_subscribe_handles));
    s_chr_fff6_subscribe_handle_count = 0;
}

static void remember_fff6_subscribe_handle(uint16_t handle)
{
    for (size_t i = 0; i < s_chr_fff6_subscribe_handle_count; i++) {
        if (s_chr_fff6_subscribe_handles[i] == handle) {
            return;
        }
    }
    if (s_chr_fff6_subscribe_handle_count < sizeof(s_chr_fff6_subscribe_handles) /
                                             sizeof(s_chr_fff6_subscribe_handles[0])) {
        s_chr_fff6_subscribe_handles[s_chr_fff6_subscribe_handle_count++] = handle;
    }
}

static bool is_fff6_subscribe_handle(uint16_t handle)
{
    for (size_t i = 0; i < s_chr_fff6_subscribe_handle_count; i++) {
        if (s_chr_fff6_subscribe_handles[i] == handle) {
            return true;
        }
    }
    return false;
}

static int discover_services(void)
{
    s_disc_state = DISC_STATE_SVCS;
    reset_gatt_state();

    int rc = ble_gattc_disc_all_svcs(s_conn_handle, on_svc_disc, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to start service discovery: %d", rc);
    }
    return rc;
}

static int discover_characteristics(void)
{
    s_disc_state = DISC_STATE_CHRS;
    int rc = ble_gattc_disc_all_chrs(s_conn_handle, s_svc_start_handle,
                                     s_svc_end_handle, on_chr_disc, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to start chr discovery: %d", rc);
    }
    return rc;
}

static int discover_descriptors_fff6(void)
{
    s_disc_state = DISC_STATE_DSCS_FFF6;
    /* Discover descriptors between FFF6 value handle and end of service */
    uint16_t start = s_chr_fff6_val_handle + 1;
    uint16_t end = s_svc_end_handle;

    /* If AFF1 exists, discovery may include its declaration handle. */
    if (s_chr_aff1_val_handle != 0 && s_chr_aff1_val_handle > start) {
        end = (uint16_t)(s_chr_aff1_val_handle - 1);
    }

    int rc = ble_gattc_disc_all_dscs(s_conn_handle, start, end,
                                     on_dsc_disc_fff6, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to start dsc discovery (FFF6): %d", rc);
    }
    return rc;
}

static int discover_descriptors_aff1(void)
{
    s_disc_state = DISC_STATE_DSCS_AFF1;
    uint16_t start = s_chr_aff1_val_handle + 1;
    uint16_t end = s_svc_end_handle;

    /* If AFF2 exists, discovery may include its declaration handle. */
    if (s_chr_aff2_val_handle != 0 && s_chr_aff2_val_handle > start) {
        end = (uint16_t)(s_chr_aff2_val_handle - 1);
    }

    int rc = ble_gattc_disc_all_dscs(s_conn_handle, start, end,
                                     on_dsc_disc_aff1, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to start dsc discovery (AFF1): %d", rc);
    }
    return rc;
}

static int subscribe_to_chr(uint16_t cccd_handle, bool marks_data_ready)
{
    uint8_t val[2] = { 0x01, 0x00 }; /* Enable notifications */
    if (marks_data_ready) {
        remember_fff6_subscribe_handle(cccd_handle);
    }
    int rc = ble_gattc_write_flat(s_conn_handle, cccd_handle,
                                  val, sizeof(val), on_write_complete, NULL);
    if (rc != 0) {
        ESP_LOGE(TAG, "Failed to write CCCD handle=%d: %d", cccd_handle, rc);
    }
    return rc;
}

/* ─── Public API called from ble_scanner ─── */

bool ble_client_connect(const ble_addr_t *addr)
{
    if (!ble_connect_gate_try_start(&s_connect_gate)) {
        ESP_LOGW(TAG, "BLE connect skipped: connection already active");
        return false;
    }

    int rc = ble_gap_connect(BLE_OWN_ADDR_PUBLIC, addr, 30000,
                             NULL, ble_client_gap_event, NULL);
    if (rc != 0) {
        ble_connect_gate_mark_idle(&s_connect_gate);
        ESP_LOGE(TAG, "Failed to connect: %d", rc);
        /* Retry scan after delay */
        esp_timer_start_once(s_reconnect_timer, RECONNECT_DELAY_MS * 1000);
        return false;
    }
    return true;
}

/* ─── Public API ─── */

void ble_client_init(void)
{
    ble_connect_gate_init(&s_connect_gate);

    /* Initialize frame decoder */
    frame_decoder_init(&s_frame_decoder);

    /* Initialize NimBLE */
    int rc = nimble_port_init();
    if (rc != 0) {
        ESP_LOGE(TAG, "nimble_port_init failed: %d", rc);
        return;
    }

    /* Configure NimBLE host callbacks */
    ble_hs_cfg.sync_cb = ble_client_on_sync;
    ble_hs_cfg.reset_cb = ble_client_on_reset;

    /* Create reconnect timer */
    const esp_timer_create_args_t timer_args = {
        .callback = reconnect_timer_cb,
        .name = "ble_reconnect",
    };
    esp_timer_create(&timer_args, &s_reconnect_timer);

    /* Start NimBLE host task */
    nimble_port_freertos_init(ble_host_task);

    ESP_LOGI(TAG, "BLE client initialized");
}

void ble_client_set_auto_remember_enabled(bool enabled)
{
    s_auto_remember_enabled = enabled;
}

void ble_client_send_button(char cmd)
{
    if (!s_connected || s_chr_aff2_val_handle == 0) {
        return; /* Silently discard if not connected */
    }

    uint8_t data = (uint8_t)cmd;
    int rc = ble_gattc_write_flat(s_conn_handle, s_chr_aff2_val_handle,
                                  &data, 1, NULL, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "Failed to send button '%c': %d", cmd, rc);
    } else {
        ESP_LOGI(TAG, "Sent button '%c'", cmd);
    }
}

bool ble_client_is_connected(void)
{
    return s_connected;
}

bool ble_client_is_ready(void)
{
    return s_connected && s_ready;
}

bool ble_client_forget_device(const uint8_t mac[6])
{
    if (s_saved_mac_filter_set && memcmp(s_saved_mac_filter, mac, 6) == 0) {
        s_saved_mac_filter_set = false;
    }

    if (!s_connected || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        return false;
    }

    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(s_conn_handle, &desc) != 0) {
        return false;
    }

    bool current_peer =
        memcmp(desc.peer_id_addr.val, mac, 6) == 0 ||
        memcmp(desc.peer_ota_addr.val, mac, 6) == 0;
    if (!current_peer) {
        return false;
    }

    s_user_selection_scan_after_disconnect = true;
    int rc = ble_gap_terminate(s_conn_handle, BLE_ERR_REM_USER_CONN_TERM);
    if (rc != 0) {
        s_user_selection_scan_after_disconnect = false;
        ESP_LOGW(TAG, "Failed to disconnect forgotten BLE peer: %d", rc);
        return false;
    }

    ESP_LOGI(TAG, "Disconnecting forgotten BLE peer");
    return true;
}

const char *ble_client_get_peer_str(void)
{
    static char buf[18] = "";
    if (!s_connected || s_conn_handle == BLE_HS_CONN_HANDLE_NONE) {
        buf[0] = '\0';
        return buf;
    }
    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(s_conn_handle, &desc) == 0) {
        snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
                 desc.peer_id_addr.val[5], desc.peer_id_addr.val[4],
                 desc.peer_id_addr.val[3], desc.peer_id_addr.val[2],
                 desc.peer_id_addr.val[1], desc.peer_id_addr.val[0]);
    }
    return buf;
}

/* ─── Scanner MAC filter persistence for reconnect ─── */

/**
 * Called internally to save the MAC filter for use during reconnect.
 * This is set by the scanner module's start function.
 */
void ble_client_set_mac_filter(const uint8_t *mac_filter, bool is_set)
{
    if (is_set && mac_filter != NULL) {
        memcpy(s_saved_mac_filter, mac_filter, 6);
        s_saved_mac_filter_set = true;
    } else {
        s_saved_mac_filter_set = false;
    }
}
