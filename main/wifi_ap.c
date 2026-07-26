#include "wifi_ap.h"
#include <string.h>
#include <stdio.h>
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "lwip/ip4_addr.h"
#include "config_manager.h"

static const char *TAG = "wifi_ap";
static volatile bool s_config_ap_enabled = false;

void wifi_ap_init(bool enable_config_ap)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    esp_netif_t *ap_netif = NULL;
    if (enable_config_ap) {
        ap_netif = esp_netif_create_default_wifi_ap();
    }
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    /* Startup config window exposes AP for Web UI; flight-only Wi-Fi keeps STA for ESP-NOW. */
    ESP_ERROR_CHECK(esp_wifi_set_mode(enable_config_ap ? WIFI_MODE_APSTA : WIFI_MODE_STA));

    /* If we have a paired peer MAC, set it as our STA MAC.
     * This is required so the TX Backpack's ESP-NOW packets
     * (addressed to the UID) are accepted by the WiFi hardware. */
    uint8_t peer_mac[6];
    if (config_manager_load_peer_mac(peer_mac)) {
        peer_mac[0] &= ~0x01u;
        esp_err_t err = esp_wifi_set_mac(WIFI_IF_STA, peer_mac);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "STA MAC set to peer UID: %02X:%02X:%02X:%02X:%02X:%02X",
                     peer_mac[0], peer_mac[1], peer_mac[2],
                     peer_mac[3], peer_mac[4], peer_mac[5]);
        } else {
            ESP_LOGW(TAG, "Failed to set STA MAC: %s", esp_err_to_name(err));
        }
    }

    char ssid[14] = "";
    if (enable_config_ap) {
        /* Generate SSID: "XC-HT-XXXXXX" using AP MAC last 3 bytes. */
        uint8_t ap_mac[6];
        esp_wifi_get_mac(WIFI_IF_AP, ap_mac);
        snprintf(ssid, sizeof(ssid), "XC-HT-%02X%02X%02X",
                 ap_mac[3], ap_mac[4], ap_mac[5]);

        wifi_config_t wifi_config = {
            .ap = {
                .password = "12345678",
                .channel  = ESPNOW_WIFI_CHANNEL,
                .max_connection = 4,
                .authmode = WIFI_AUTH_WPA2_PSK,
                .pmf_cfg  = { .required = false },
            },
        };
        strncpy((char *)wifi_config.ap.ssid, ssid, sizeof(wifi_config.ap.ssid) - 1);
        wifi_config.ap.ssid_len = (uint8_t)strlen(ssid);

        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    }

    /* Set AP IP before esp_wifi_start(), otherwise the default DHCP server
     * briefly starts on 192.168.4.1 before being reconfigured. */
    if (ap_netif) {
        esp_netif_ip_info_t ip_info;
        IP4_ADDR(&ip_info.ip,      10, 0, 0, 1);
        IP4_ADDR(&ip_info.gw,       0, 0, 0, 0);
        IP4_ADDR(&ip_info.netmask, 255, 255, 255, 0);
        esp_err_t dhcp_err = esp_netif_dhcps_stop(ap_netif);
        if (dhcp_err != ESP_OK && dhcp_err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
            ESP_LOGW(TAG, "Failed to stop AP DHCP server: %s", esp_err_to_name(dhcp_err));
        }
        ESP_ERROR_CHECK(esp_netif_set_ip_info(ap_netif, &ip_info));
        dhcp_err = esp_netif_dhcps_start(ap_netif);
        if (dhcp_err != ESP_OK && dhcp_err != ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) {
            ESP_LOGW(TAG, "Failed to start AP DHCP server: %s", esp_err_to_name(dhcp_err));
        }
    }

    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE));
    s_config_ap_enabled = enable_config_ap;

    /* Enable Long-Range protocol on STA interface for better ESP-NOW range.
     * NOTE: LR mode increases per-packet RF airtime (~2-4x vs 11n).
     * Disable if ESP-NOW peer is within ~50m to reduce RF contention with BLE. */
    // esp_wifi_set_protocol(WIFI_IF_STA,
    //                       WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G |
    //                       WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR);

    if (enable_config_ap) {
        ESP_LOGI(TAG, "Wi-Fi APSTA started, SSID: %s, IP: 10.0.0.1, ch: %d",
                 ssid, ESPNOW_WIFI_CHANNEL);
    } else {
        ESP_LOGI(TAG, "Wi-Fi STA started for ESP-NOW, ch: %d", ESPNOW_WIFI_CHANNEL);
    }
}

void wifi_ap_disable_config_ap(void)
{
    if (!s_config_ap_enabled) {
        return;
    }

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE));
    s_config_ap_enabled = false;
    ESP_LOGI(TAG, "Wi-Fi config AP disabled; STA remains active for ESP-NOW");
}

bool wifi_ap_is_config_ap_enabled(void)
{
    return s_config_ap_enabled;
}
