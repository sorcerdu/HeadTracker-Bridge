#ifndef WIFI_AP_H
#define WIFI_AP_H

/**
 * Initialize Wi-Fi in APSTA mode.
 * SSID is auto-generated as "XC-HT-XXXXXX" (AP MAC last 3 bytes).
 * Password: "12345678", channel 1, IP 10.0.0.1, gateway 0.0.0.0.
 * STA interface used for ESP-NOW; MAC set to paired peer UID if available.
 */
void wifi_ap_init(void);

#endif /* WIFI_AP_H */
