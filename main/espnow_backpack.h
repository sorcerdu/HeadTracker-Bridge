#ifndef ESPNOW_BACKPACK_H
#define ESPNOW_BACKPACK_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    ESPNOW_STATE_NO_PEER,    /* never paired */
    ESPNOW_STATE_BINDING,    /* waiting for BIND packet */
    ESPNOW_STATE_SENDING,    /* paired, recent send success */
    ESPNOW_STATE_SEND_FAIL,  /* paired, but recent sends all failed */
} espnow_state_t;

/**
 * Initialize ESP-NOW and start the backpack receiver.
 * Must be called after wifi_ap_init().
 */
void espnow_backpack_init(bool start_binding);

/**
 * Start the ELRS Backpack binding window explicitly.
 * Returns false if ESP-NOW is not initialized.
 */
bool espnow_backpack_start_binding(void);

/**
 * Return true if currently in binding mode.
 */
bool espnow_backpack_is_binding(void);

/**
 * Return current ESP-NOW state for status reporting.
 */
espnow_state_t espnow_backpack_get_state(void);

/**
 * Return the paired peer MAC as a formatted string "XX:XX:XX:XX:XX:XX".
 * Returns empty string if not paired.
 */
const char *espnow_backpack_get_peer_str(void);

#endif /* ESPNOW_BACKPACK_H */
