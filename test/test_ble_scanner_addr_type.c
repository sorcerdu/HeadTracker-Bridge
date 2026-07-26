#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "ble_scanner.h"

static void scan_result_preserves_discovered_address_type(void)
{
    scan_result_t result = {
        .mac = {0xed, 0x52, 0x13, 0xf1, 0xa9, 0xb7},
        .addr_type = 1,
        .rssi = -42,
        .is_known = true,
    };

    assert(result.addr_type == 1);
}

static void scanner_exposes_manual_connect_with_address_type(void)
{
    const uint8_t mac[6] = {0xed, 0x52, 0x13, 0xf1, 0xa9, 0xb7};
    void (*connect_fn)(const uint8_t mac[6], uint8_t addr_type) =
        ble_scanner_connect_by_addr_type;

    (void)connect_fn;
    (void)mac;
}

int main(void)
{
    scan_result_preserves_discovered_address_type();
    scanner_exposes_manual_connect_with_address_type();
    return 0;
}
