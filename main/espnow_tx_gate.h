#ifndef ESPNOW_TX_GATE_H
#define ESPNOW_TX_GATE_H

#include <stdbool.h>

static inline bool espnow_tx_gate_can_send(bool has_peer,
                                           bool binding_mode,
                                           bool ble_ready)
{
    return has_peer && !binding_mode && ble_ready;
}

#endif /* ESPNOW_TX_GATE_H */
