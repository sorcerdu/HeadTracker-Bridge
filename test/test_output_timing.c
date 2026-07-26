#include <assert.h>
#include <stdint.h>

#include "output_timing.h"

static void output_timing_defaults_match_flight_safety_policy(void)
{
    assert(OUTPUT_STALE_TIMEOUT_US == 500000);
    assert(OUTPUT_FAILSAFE_TIMEOUT_US == 2000000);
}

int main(void)
{
    output_timing_defaults_match_flight_safety_policy();
    return 0;
}
