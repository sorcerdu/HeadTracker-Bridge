#ifndef BLE_SCANNER_H
#define BLE_SCANNER_H

#include <stdint.h>
#include <stdbool.h>
#include "config_manager.h"

/* ------------------------------------------------------------------ */
/* Scan result list (exposed for HTTP API)                              */
/* ------------------------------------------------------------------ */

#define MAX_SCAN_RESULTS 8

typedef struct {
    uint8_t mac[6];
    int8_t  rssi;
    bool    is_known;
} scan_result_t;

typedef struct {
    scan_result_t items[MAX_SCAN_RESULTS];
    uint8_t count;
} scan_result_list_t;

/**
 * Start BLE scanning with auto-pairing strategy:
 * - If a known device is found during scan, connect immediately.
 * - If no known devices exist and only 1 HeadTracker is found after 3s,
 *   auto-connect and remember it.
 * - If multiple unknown devices are found, wait for user selection via Web UI.
 */
void ble_scanner_start_with_strategy(const known_device_list_t *known);

/**
 * Legacy start: scan and connect to a specific MAC (used for reconnection).
 */
void ble_scanner_start(const uint8_t *mac_filter);

/**
 * Stop BLE scanning.
 */
void ble_scanner_stop(void);

/**
 * Get current scan results (thread-safe copy).
 */
void ble_scanner_get_results(scan_result_list_t *out);

/**
 * User selected a device from the Web UI — connect to it.
 */
void ble_scanner_connect_by_mac(const uint8_t mac[6]);

/**
 * Returns true if scanner is waiting for user to pick a device.
 */
bool ble_scanner_is_waiting_user(void);

/**
 * Returns true if scanner is actively scanning.
 */
bool ble_scanner_is_scanning(void);

#endif /* BLE_SCANNER_H */
