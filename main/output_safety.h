#ifndef OUTPUT_SAFETY_H
#define OUTPUT_SAFETY_H

#include <stdbool.h>
#include <stdint.h>

#include "channel_store.h"

typedef enum {
    OUTPUT_DATA_OK = 0,
    OUTPUT_DATA_STALE,
    OUTPUT_DATA_FAILSAFE,
} output_data_state_t;

output_data_state_t output_safety_apply(uint16_t *channels,
                                        uint8_t count,
                                        bool has_data,
                                        int64_t age_us,
                                        int64_t stale_timeout_us,
                                        int64_t failsafe_timeout_us);

#endif /* OUTPUT_SAFETY_H */
