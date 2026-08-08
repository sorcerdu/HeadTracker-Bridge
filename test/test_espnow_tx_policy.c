#include <assert.h>
#include <stdbool.h>

#include "espnow_tx_policy.h"

static void sends_freely_when_config_ap_is_closed(void)
{
    espnow_tx_ap_probe_t probe;
    espnow_tx_ap_probe_init(&probe);

    assert(espnow_tx_policy_should_send(1000, false, false, &probe) == true);
    assert(espnow_tx_policy_should_send(1020, false, false, &probe) == true);
}

static void throttles_recently_working_link_while_config_ap_is_open(void)
{
    espnow_tx_ap_probe_t probe;
    espnow_tx_ap_probe_init(&probe);

    assert(espnow_tx_policy_should_send(1000, true, true, &probe) == true);
    assert(espnow_tx_policy_should_send(1020, true, true, &probe) == false);
    assert(espnow_tx_policy_should_send(1099, true, true, &probe) == false);
    assert(espnow_tx_policy_should_send(1100, true, true, &probe) == true);
}

static void throttles_failed_peer_while_config_ap_is_open(void)
{
    espnow_tx_ap_probe_t probe;
    espnow_tx_ap_probe_init(&probe);

    assert(espnow_tx_policy_should_send(1000, true, false, &probe) == true);
    assert(espnow_tx_policy_should_send(1020, true, false, &probe) == false);
    assert(espnow_tx_policy_should_send(1999, true, false, &probe) == false);
    assert(espnow_tx_policy_should_send(2000, true, false, &probe) == true);
}

static void recovers_to_immediate_probe_after_open_loop_send(void)
{
    espnow_tx_ap_probe_t probe;
    espnow_tx_ap_probe_init(&probe);

    assert(espnow_tx_policy_should_send(1000, true, false, &probe) == true);
    assert(espnow_tx_policy_should_send(1020, false, false, &probe) == true);
    assert(espnow_tx_policy_should_send(1040, true, false, &probe) == true);
}

static void recent_ok_window_expires_after_timeout(void)
{
    assert(espnow_tx_policy_link_recent_ok(3999, 1000) == true);
    assert(espnow_tx_policy_link_recent_ok(4000, 1000) == false);
    assert(espnow_tx_policy_link_recent_ok(4000, 0) == false);
}

int main(void)
{
    sends_freely_when_config_ap_is_closed();
    throttles_recently_working_link_while_config_ap_is_open();
    throttles_failed_peer_while_config_ap_is_open();
    recovers_to_immediate_probe_after_open_loop_send();
    recent_ok_window_expires_after_timeout();
    return 0;
}
