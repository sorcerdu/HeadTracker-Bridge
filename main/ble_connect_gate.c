#include "ble_connect_gate.h"

void ble_connect_gate_init(ble_connect_gate_t *gate)
{
    atomic_store(&gate->state, BLE_CONNECT_GATE_IDLE);
}

bool ble_connect_gate_try_start(ble_connect_gate_t *gate)
{
    int expected = BLE_CONNECT_GATE_IDLE;
    return atomic_compare_exchange_strong(&gate->state, &expected,
                                          BLE_CONNECT_GATE_CONNECTING);
}

void ble_connect_gate_mark_connected(ble_connect_gate_t *gate)
{
    atomic_store(&gate->state, BLE_CONNECT_GATE_CONNECTED);
}

void ble_connect_gate_mark_idle(ble_connect_gate_t *gate)
{
    atomic_store(&gate->state, BLE_CONNECT_GATE_IDLE);
}

bool ble_connect_gate_is_busy(const ble_connect_gate_t *gate)
{
    return atomic_load(&gate->state) != BLE_CONNECT_GATE_IDLE;
}
