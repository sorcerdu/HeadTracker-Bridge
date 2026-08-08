#ifndef BLE_CLIENT_H
#define BLE_CLIENT_H

#include <stdbool.h>
#include <stdint.h>

/**
 * Initialize the NimBLE host and BLE client.
 * Must be called once from app_main() before ble_scanner_start().
 */
void ble_client_init(void);

/**
 * Enable or disable automatic persistence of newly connected HeadTracker MACs.
 * Flight mode should keep this disabled to avoid NVS writes on the realtime path.
 */
void ble_client_set_auto_remember_enabled(bool enabled);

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
 * Check if the BLE data path is ready for forwarding.
 *
 * This becomes true only after the channel notification characteristic has
 * been discovered and subscribed. A GAP connection alone is not enough.
 */
bool ble_client_is_ready(void);

/**
 * Forget a head tracker at runtime. If it is the currently connected peer,
 * disconnect and restart scanning in user-selection mode.
 *
 * @return true if the current BLE connection was terminated, false otherwise.
 */
bool ble_client_forget_device(const uint8_t mac[6]);

/**
 * Get the MAC address of the connected peer as a string.
 * Returns "" if not connected.
 */
const char *ble_client_get_peer_str(void);

#endif /* BLE_CLIENT_H */
