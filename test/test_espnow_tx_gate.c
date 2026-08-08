#include <assert.h>
#include <stdbool.h>

#include "espnow_tx_gate.h"

static void blocks_until_ble_data_path_is_ready(void)
{
    assert(espnow_tx_gate_can_send(true, false, false) == false);
    assert(espnow_tx_gate_can_send(true, false, true) == true);
}

static void blocks_without_peer_or_during_binding(void)
{
    assert(espnow_tx_gate_can_send(false, false, true) == false);
    assert(espnow_tx_gate_can_send(true, true, true) == false);
}

int main(void)
{
    blocks_until_ble_data_path_is_ready();
    blocks_without_peer_or_during_binding();
    return 0;
}
