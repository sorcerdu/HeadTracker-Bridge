#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "ble_gatt_helpers.h"

static void fallback_candidates_stay_inside_descriptor_range(void)
{
    uint16_t handles[2] = {0};

    size_t count = ble_gatt_cccd_fallback_candidates(18, 20, handles, 2);

    assert(count == 2);
    assert(handles[0] == 19);
    assert(handles[1] == 20);
}

static void fallback_candidates_are_empty_when_range_is_exhausted(void)
{
    uint16_t handles[2] = {0};

    size_t count = ble_gatt_cccd_fallback_candidates(18, 18, handles, 2);

    assert(count == 0);
}

static void fallback_candidates_respect_output_capacity(void)
{
    uint16_t handles[1] = {0};

    size_t count = ble_gatt_cccd_fallback_candidates(21, 23, handles, 1);

    assert(count == 1);
    assert(handles[0] == 22);
}

static void descriptor_end_excludes_next_characteristic_declaration(void)
{
    assert(ble_gatt_descriptor_end_before_next_value(24, 21) == 19);
    assert(ble_gatt_descriptor_end_before_next_value(24, 24) == 22);
}

static void fallback_candidates_exclude_next_characteristic_declaration(void)
{
    uint16_t handles[2] = {0};
    uint16_t descriptor_end = ble_gatt_descriptor_end_before_next_value(24, 21);

    size_t count = ble_gatt_cccd_fallback_candidates(18, descriptor_end, handles, 2);

    assert(count == 1);
    assert(handles[0] == 19);
}

int main(void)
{
    fallback_candidates_stay_inside_descriptor_range();
    fallback_candidates_are_empty_when_range_is_exhausted();
    fallback_candidates_respect_output_capacity();
    descriptor_end_excludes_next_characteristic_declaration();
    fallback_candidates_exclude_next_characteristic_declaration();
    return 0;
}
