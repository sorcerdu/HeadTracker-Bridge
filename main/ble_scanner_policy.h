#ifndef BLE_SCANNER_POLICY_H
#define BLE_SCANNER_POLICY_H

#include <stdbool.h>
#include <stdint.h>

static inline bool ble_scanner_policy_should_connect_strategy(
    bool collecting,
    bool waiting_user,
    bool discovered_is_known,
    uint8_t known_count,
    uint8_t result_count)
{
    if (!(collecting || waiting_user)) {
        return false;
    }

    if (discovered_is_known) {
        return true;
    }

    return waiting_user && known_count == 0 && result_count == 1;
}

#endif /* BLE_SCANNER_POLICY_H */
