#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "output_safety.h"

static void fresh_data_is_left_unchanged(void)
{
    uint16_t channels[3] = {1200, 1500, 1800};

    output_data_state_t state = output_safety_apply(
        channels, 3, true, 100000, 500000, 2000000);

    assert(state == OUTPUT_DATA_OK);
    assert(channels[0] == 1200);
    assert(channels[1] == 1500);
    assert(channels[2] == 1800);
}

static void stale_data_is_reported_but_not_centered_before_failsafe(void)
{
    uint16_t channels[3] = {1200, 1500, 1800};

    output_data_state_t state = output_safety_apply(
        channels, 3, true, 700000, 500000, 2000000);

    assert(state == OUTPUT_DATA_STALE);
    assert(channels[0] == 1200);
    assert(channels[1] == 1500);
    assert(channels[2] == 1800);
}

static void missing_data_is_centered(void)
{
    uint16_t channels[3] = {1200, 1400, 1800};

    output_data_state_t state = output_safety_apply(
        channels, 3, false, 0, 500000, 2000000);

    assert(state == OUTPUT_DATA_FAILSAFE);
    assert(channels[0] == 1500);
    assert(channels[1] == 1500);
    assert(channels[2] == 1500);
}

static void failsafe_age_is_centered(void)
{
    uint16_t channels[3] = {1200, 1400, 1800};

    output_data_state_t state = output_safety_apply(
        channels, 3, true, 2500000, 500000, 2000000);

    assert(state == OUTPUT_DATA_FAILSAFE);
    assert(channels[0] == 1500);
    assert(channels[1] == 1500);
    assert(channels[2] == 1500);
}

int main(void)
{
    fresh_data_is_left_unchanged();
    stale_data_is_reported_but_not_centered_before_failsafe();
    missing_data_is_centered();
    failsafe_age_is_centered();
    return 0;
}
