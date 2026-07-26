#ifndef WIFI_AP_H
#define WIFI_AP_H

#include <stdbool.h>

#define ESPNOW_WIFI_CHANNEL 1

/**
 * Initialize Wi-Fi in APSTA mode for configuration or STA mode for flight.
 * SSID is auto-generated as "XC-HT-XXXXXX" (AP MAC last 3 bytes).
 * Password: "12345678", channel 1, IP 10.0.0.1, gateway 0.0.0.0.
 * STA interface used for ESP-NOW; MAC set to paired peer UID if available.
 */
void wifi_ap_init(bool enable_config_ap);
void wifi_ap_disable_config_ap(void);
bool wifi_ap_is_config_ap_enabled(void);

#endif /* WIFI_AP_H */
