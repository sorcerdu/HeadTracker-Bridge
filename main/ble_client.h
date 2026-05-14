#ifndef BLE_CLIENT_H
#define BLE_CLIENT_H

#include <stdbool.h>

/**
 * Initialize the NimBLE host and BLE client.
 * Must be called once from app_main() before ble_scanner_start().
 */
void ble_client_init(void);

/**
 * Send a button press command to the head unit.
 * Writes 'R' (short press) or 'L' (long press) to characteristic 0xAFF2.
 * Silently discards if not connected.
 *
 * @param cmd  'R' for reset center, 'L' for long press.
 */
void ble_client_send_button(char cmd);

/**
 * Check if the BLE client is currently connected to a head unit.
 *
 * @return true if connected, false otherwise.
 */
bool ble_client_is_connected(void);

/**
 * Get the MAC address of the connected peer as a string.
 * Returns "" if not connected.
 */
const char *ble_client_get_peer_str(void);

#endif /* BLE_CLIENT_H */
