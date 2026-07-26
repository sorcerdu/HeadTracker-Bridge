#ifndef BLE_CONNECT_GATE_H
#define BLE_CONNECT_GATE_H

#include <stdbool.h>
#include <stdatomic.h>

typedef enum {
    BLE_CONNECT_GATE_IDLE,
    BLE_CONNECT_GATE_CONNECTING,
    BLE_CONNECT_GATE_CONNECTED,
} ble_connect_gate_state_t;

typedef struct {
    atomic_int state;
} ble_connect_gate_t;

void ble_connect_gate_init(ble_connect_gate_t *gate);
bool ble_connect_gate_try_start(ble_connect_gate_t *gate);
void ble_connect_gate_mark_connected(ble_connect_gate_t *gate);
void ble_connect_gate_mark_idle(ble_connect_gate_t *gate);
bool ble_connect_gate_is_busy(const ble_connect_gate_t *gate);

#endif /* BLE_CONNECT_GATE_H */
