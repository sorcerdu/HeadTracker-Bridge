#include <assert.h>
#include <stdbool.h>

#include "ble_connect_gate.h"

static void duplicate_start_is_rejected_while_connecting(void)
{
    ble_connect_gate_t gate;
    ble_connect_gate_init(&gate);

    assert(ble_connect_gate_try_start(&gate) == true);
    assert(ble_connect_gate_try_start(&gate) == false);
    assert(ble_connect_gate_is_busy(&gate) == true);
}

static void duplicate_start_is_rejected_while_connected(void)
{
    ble_connect_gate_t gate;
    ble_connect_gate_init(&gate);

    assert(ble_connect_gate_try_start(&gate) == true);
    ble_connect_gate_mark_connected(&gate);

    assert(ble_connect_gate_try_start(&gate) == false);
    assert(ble_connect_gate_is_busy(&gate) == true);
}

static void failed_or_disconnected_connection_allows_retry(void)
{
    ble_connect_gate_t gate;
    ble_connect_gate_init(&gate);

    assert(ble_connect_gate_try_start(&gate) == true);
    ble_connect_gate_mark_idle(&gate);
    assert(ble_connect_gate_try_start(&gate) == true);

    ble_connect_gate_mark_connected(&gate);
    ble_connect_gate_mark_idle(&gate);
    assert(ble_connect_gate_try_start(&gate) == true);
}

int main(void)
{
    duplicate_start_is_rejected_while_connecting();
    duplicate_start_is_rejected_while_connected();
    failed_or_disconnected_connection_allows_retry();
    return 0;
}
