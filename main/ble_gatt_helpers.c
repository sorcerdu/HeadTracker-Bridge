#include "ble_gatt_helpers.h"

size_t ble_gatt_cccd_fallback_candidates(uint16_t value_handle,
                                         uint16_t descriptor_end_handle,
                                         uint16_t *out_handles,
                                         size_t out_capacity)
{
    if (!out_handles || out_capacity == 0 || descriptor_end_handle <= value_handle) {
        return 0;
    }

    size_t count = 0;
    for (uint16_t handle = value_handle + 1;
         handle <= descriptor_end_handle && count < out_capacity;
         handle++) {
        out_handles[count++] = handle;
    }
    return count;
}

uint16_t ble_gatt_descriptor_end_before_next_value(uint16_t service_end_handle,
                                                   uint16_t next_value_handle)
{
    if (next_value_handle > 1) {
        uint16_t declaration_handle = (uint16_t)(next_value_handle - 1);
        if (declaration_handle > 0 && declaration_handle <= service_end_handle) {
            return (uint16_t)(declaration_handle - 1);
        }
    }

    return service_end_handle;
}
