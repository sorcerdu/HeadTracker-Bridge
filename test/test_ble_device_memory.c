#include <assert.h>
#include <stdbool.h>
#include <string.h>

#include "ble_device_memory.h"

static const uint8_t MAC_A[6] = {0xed, 0x52, 0x13, 0xf1, 0xa9, 0xb7};
static const uint8_t MAC_B[6] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};

static void forgetting_device_updates_known_list_and_scan_flags(void)
{
    known_device_list_t known = {
        .count = 2,
        .macs = {
            {0xed, 0x52, 0x13, 0xf1, 0xa9, 0xb7},
            {0x11, 0x22, 0x33, 0x44, 0x55, 0x66},
        },
    };
    scan_result_list_t results = {
        .count = 2,
        .items = {
            {.mac = {0xed, 0x52, 0x13, 0xf1, 0xa9, 0xb7}, .is_known = true},
            {.mac = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66}, .is_known = true},
        },
    };

    assert(ble_device_memory_forget(&known, &results, MAC_A) == true);
    assert(known.count == 1);
    assert(memcmp(known.macs[0], MAC_B, 6) == 0);
    assert(results.items[0].is_known == false);
    assert(results.items[1].is_known == true);
}

static void forgetting_unknown_device_only_recomputes_scan_flags(void)
{
    known_device_list_t known = {
        .count = 1,
        .macs = {{0x11, 0x22, 0x33, 0x44, 0x55, 0x66}},
    };
    scan_result_list_t results = {
        .count = 2,
        .items = {
            {.mac = {0xed, 0x52, 0x13, 0xf1, 0xa9, 0xb7}, .is_known = true},
            {.mac = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66}, .is_known = false},
        },
    };

    assert(ble_device_memory_forget(&known, &results, MAC_A) == false);
    assert(known.count == 1);
    assert(results.items[0].is_known == false);
    assert(results.items[1].is_known == true);
}

int main(void)
{
    forgetting_device_updates_known_list_and_scan_flags();
    forgetting_unknown_device_only_recomputes_scan_flags();
    return 0;
}
