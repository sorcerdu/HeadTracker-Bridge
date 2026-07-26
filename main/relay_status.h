#ifndef RELAY_STATUS_H
#define RELAY_STATUS_H

#include <stdbool.h>
#include "espnow_backpack.h"

typedef enum {
    RELAY_STATE_WAITING_BLE,
    RELAY_STATE_INPUT_STALE,
    RELAY_STATE_WAITING_PEER,
    RELAY_STATE_BINDING,
    RELAY_STATE_FORWARDING,
    RELAY_STATE_OUTPUT_ERROR,
} relay_state_t;

typedef struct {
    relay_state_t state;
    const char *code;
    const char *label;
    const char *input;
    const char *relay;
    const char *output;
    const char *action;
} relay_status_view_t;

relay_status_view_t relay_status_derive(bool ble_connected,
                                        bool ble_stale,
                                        espnow_state_t espnow_state);

#endif /* RELAY_STATUS_H */
