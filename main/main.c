#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "config_manager.h"
#include "config_ap_lifecycle.h"
#include "output_capabilities.h"
#include "channel_store.h"
#include "output_safety.h"
#include "output_timing.h"
#include "led_status.h"
#include "ble_client.h"
#include "ble_scanner.h"
#include "ppm_output.h"
#include "crsf_output.h"
#include "wifi_ap.h"
#include "http_server.h"
#include "espnow_backpack.h"

static const char *TAG = "xc_ht_bridge";

static receiver_config_t s_config;
static volatile bool s_ble_was_connected = false;

#define CONFIG_AP_STARTUP_WINDOW_MS 120000u
#define CONFIG_AP_IDLE_TIMEOUT_MS   120000u

static void output_task(void *arg)
{
    (void)arg;
    uint16_t channels[HT_NUM_CHANNELS];
    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(OUTPUT_TASK_PERIOD_MS));

        bool has_data = false;
        int64_t age_us = 0;
        channel_store_get_snapshot(channels, HT_NUM_CHANNELS, &has_data, &age_us);
        output_data_state_t data_state = output_safety_apply(
            channels, HT_NUM_CHANNELS, has_data, age_us,
            OUTPUT_STALE_TIMEOUT_US, OUTPUT_FAILSAFE_TIMEOUT_US);

        /* Update LED based on connection/staleness */
        bool connected = ble_client_is_connected();

        if (!connected) {
            led_status_set(LED_STATE_SCANNING);
        } else if (data_state != OUTPUT_DATA_OK) {
            led_status_set(LED_STATE_DATA_LOSS);
        } else {
            led_status_set(LED_STATE_CONNECTED);
        }

        /* Track connection state transitions */
        s_ble_was_connected = connected;

        /* Output channels */
        if (s_config.output_mode == OUTPUT_MODE_PPM) {
            ppm_output_update(channels, HT_NUM_CHANNELS);
        } else {
            crsf_output_update(channels, HT_NUM_CHANNELS);
        }
    }
}

static void config_ap_lifetime_task(void *arg)
{
    (void)arg;
    config_ap_lifecycle_t lifecycle;
    uint32_t started_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
    config_ap_lifecycle_init(&lifecycle, started_ms,
                             CONFIG_AP_STARTUP_WINDOW_MS,
                             CONFIG_AP_IDLE_TIMEOUT_MS);
    ESP_LOGI(TAG, "Config AP window active: startup=%us, idle=%us",
             (unsigned)(CONFIG_AP_STARTUP_WINDOW_MS / 1000u),
             (unsigned)(CONFIG_AP_IDLE_TIMEOUT_MS / 1000u));

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        if (http_server_has_activity()) {
            config_ap_lifecycle_mark_http_activity(&lifecycle,
                                                   http_server_last_activity_ms());
        }

        uint32_t now_ms = (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
        if (config_ap_lifecycle_should_close(&lifecycle, now_ms,
                                             espnow_backpack_is_binding())) {
            wifi_ap_disable_config_ap();
            ble_client_set_auto_remember_enabled(false);
            ESP_LOGI(TAG, "Config AP closed after %s timeout",
                     lifecycle.has_http_activity ? "HTTP idle" : "startup window");
            break;
        }
    }

    vTaskDelete(NULL);
}

static void create_app_task(TaskFunction_t task_func,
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

void app_main(void)
{
    /* 1. Initialize NVS */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    /* 2. Initialize config storage. Every boot exposes a short setup window. */
    config_manager_init();
    ESP_LOGI(TAG, "XC-HT-Bridge starting");
    ESP_LOGI(TAG, "Boot mode: FLIGHT; config AP window open for %us",
             (unsigned)(CONFIG_AP_STARTUP_WINDOW_MS / 1000u));

    /* 3. Load config */
    config_manager_load(&s_config);
    s_config.output_mode = output_capabilities_normalize_mode(s_config.output_mode);
    ESP_LOGI(TAG, "Config: mode=%s, mac_set=%d",
             s_config.output_mode == OUTPUT_MODE_PPM ? "PPM" : "CRSF",
             s_config.mac_filter_set);

    /* 4. Init channel store */
    channel_store_init();

    /* 5. Init LED status */
    led_status_init();
    led_status_set(LED_STATE_SCANNING);

    /* 6. Expose AP/HTTP before BLE scanning so setup is reachable immediately.
     * It will close automatically if nobody opens the Web UI. */
    wifi_ap_init(true);
    http_server_start();

    /* 7. Init BLE client and start scanner with strategy */
    ble_client_init();
    ble_client_set_auto_remember_enabled(true);
    known_device_list_t known;
    config_manager_load_known_devices(&known);
    ble_scanner_start_with_strategy(&known);

    /* 8. Init output (PPM or CRSF based on config) */
    if (s_config.output_mode == OUTPUT_MODE_PPM) {
        ppm_output_init((gpio_num_t)CONFIG_HT_PPM_GPIO);
    } else {
        crsf_output_init((gpio_num_t)CONFIG_HT_CRSF_TX_GPIO);
    }

    /* 10. Init ESP-NOW backpack (must be after wifi_ap_init).
     * Binding is started explicitly from the config Web UI. */
    espnow_backpack_init(false);

    /* 11. Create output task */
    create_app_task(output_task, "output_task", 4096, NULL, 4, NULL);
    create_app_task(config_ap_lifetime_task, "config_ap_life", 3072, NULL, 1, NULL);

    ESP_LOGI(TAG, "Initialization complete");
}
