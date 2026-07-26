#ifndef BLE_GATT_HELPERS_H
#define BLE_GATT_HELPERS_H

#include <stddef.h>
#include <stdint.h>

size_t ble_gatt_cccd_fallback_candidates(uint16_t value_handle,
                                         uint16_t descriptor_end_handle,
                                         uint16_t *out_handles,
                                         size_t out_capacity);

uint16_t ble_gatt_descriptor_end_before_next_value(uint16_t service_end_handle,
                                                   uint16_t next_value_handle);

#endif /* BLE_GATT_HELPERS_H */
