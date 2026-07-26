#ifndef BLE_DEVICE_MEMORY_H
#define BLE_DEVICE_MEMORY_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "ble_scanner.h"
#include "config_manager.h"

static inline bool ble_device_memory_contains(const known_device_list_t *known,
                                              const uint8_t mac[6])
{
    for (int i = 0; i < known->count; i++) {
        if (memcmp(known->macs[i], mac, 6) == 0) {
            return true;
        }
    }
    return false;
}

static inline bool ble_device_memory_remove_known(known_device_list_t *known,
                                                  const uint8_t mac[6])
{
    for (int i = 0; i < known->count; i++) {
        if (memcmp(known->macs[i], mac, 6) == 0) {
            for (int j = i; j < known->count - 1; j++) {
                memcpy(known->macs[j], known->macs[j + 1], 6);
            }
            known->count--;
            return true;
        }
    }
    return false;
}

static inline void ble_device_memory_refresh_scan_flags(scan_result_list_t *results,
                                                        const known_device_list_t *known)
{
    for (int i = 0; i < results->count; i++) {
        results->items[i].is_known =
            ble_device_memory_contains(known, results->items[i].mac);
    }
}

static inline bool ble_device_memory_forget(known_device_list_t *known,
                                            scan_result_list_t *results,
                                            const uint8_t mac[6])
{
    bool removed = ble_device_memory_remove_known(known, mac);
    ble_device_memory_refresh_scan_flags(results, known);
    return removed;
}

#endif /* BLE_DEVICE_MEMORY_H */
