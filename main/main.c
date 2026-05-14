#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "config_manager.h"
#include "channel_store.h"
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

#define OUTPUT_TASK_PERIOD_MS  10   /* 100 Hz */
#define STALE_TIMEOUT_US      500000   /* 500 ms — LED changes to DATA_LOSS */
#define FAILSAFE_TIMEOUT_US   2000000  /* 2 s — channels return to center */

static void output_task(void *arg)
{
    (void)arg;
    uint16_t channels[HT_NUM_CHANNELS];
    TickType_t last_wake = xTaskGetTickCount();

    while (1) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(OUTPUT_TASK_PERIOD_MS));

        channel_store_get(channels, HT_NUM_CHANNELS);

        /* Update LED based on connection/staleness */
        bool connected = ble_client_is_connected();
        bool stale = channel_store_is_stale(STALE_TIMEOUT_US);
        bool failsafe = channel_store_is_stale(FAILSAFE_TIMEOUT_US);

        if (!connected) {
            led_status_set(LED_STATE_SCANNING);
        } else if (stale) {
            led_status_set(LED_STATE_DATA_LOSS);
        } else {
            led_status_set(LED_STATE_CONNECTED);
        }

        /* Failsafe: return all channels to center after 2s of no data */
        if (failsafe) {
            for (int i = 0; i < HT_NUM_CHANNELS; i++) {
                channels[i] = HT_CHANNEL_CENTER;
            }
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

void app_main(void)
{
    /* 1. Initialize NVS */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "XC-HT-Bridge starting");

    /* 2. Load config */
    config_manager_init();
    config_manager_load(&s_config);
    ESP_LOGI(TAG, "Config: mode=%s, mac_set=%d",
             s_config.output_mode == OUTPUT_MODE_PPM ? "PPM" : "CRSF",
             s_config.mac_filter_set);

    /* 3. Init channel store */
    channel_store_init();

    /* 4. Init LED status */
    led_status_init();
    led_status_set(LED_STATE_SCANNING);

    /* 5. Init BLE client and start scanner with strategy */
    ble_client_init();
    known_device_list_t known;
    config_manager_load_known_devices(&known);
    ble_scanner_start_with_strategy(&known);

    /* 6. Init output (PPM or CRSF based on config) */
    if (s_config.output_mode == OUTPUT_MODE_PPM) {
        ppm_output_init((gpio_num_t)CONFIG_HT_PPM_GPIO);
    } else {
        crsf_output_init((gpio_num_t)CONFIG_HT_CRSF_TX_GPIO);
    }

    /* 7. Init Wi-Fi AP and start HTTP server */
    wifi_ap_init();
    http_server_start();

    /* 8. Init ESP-NOW backpack (must be after wifi_ap_init) */
    espnow_backpack_init();

    /* 9. Create output task */
    xTaskCreate(output_task, "output_task", 4096, NULL, 4, NULL);

    ESP_LOGI(TAG, "Initialization complete");
}
