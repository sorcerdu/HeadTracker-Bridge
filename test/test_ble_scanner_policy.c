#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "ble_scanner_policy.h"

static void known_device_connects_during_collect_window(void)
{
    assert(ble_scanner_policy_should_connect_strategy(
        true, false, true, 1, 1) == true);
}

static void known_device_connects_after_waiting_for_user(void)
{
    assert(ble_scanner_policy_should_connect_strategy(
        false, true, true, 1, 1) == true);
}

static void single_unknown_late_device_connects_when_no_known_devices_exist(void)
{
    assert(ble_scanner_policy_should_connect_strategy(
        false, true, false, 0, 1) == true);
}

static void unknown_late_device_does_not_auto_connect_when_known_devices_exist(void)
{
    assert(ble_scanner_policy_should_connect_strategy(
        false, true, false, 1, 1) == false);
}

static void strategy_policy_is_inactive_outside_strategy_states(void)
{
    assert(ble_scanner_policy_should_connect_strategy(
        false, false, true, 1, 1) == false);
}

int main(void)
{
    known_device_connects_during_collect_window();
    known_device_connects_after_waiting_for_user();
    single_unknown_late_device_connects_when_no_known_devices_exist();
    unknown_late_device_does_not_auto_connect_when_known_devices_exist();
    strategy_policy_is_inactive_outside_strategy_states();
    return 0;
}
