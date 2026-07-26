#include "output_safety.h"

output_data_state_t output_safety_apply(uint16_t *channels,
                                        uint8_t count,
                                        bool has_data,
                                        int64_t age_us,
                                        int64_t stale_timeout_us,
                                        int64_t failsafe_timeout_us)
{
    if (!has_data || age_us > failsafe_timeout_us) {
        if (channels) {
            for (uint8_t i = 0; i < count; i++) {
                channels[i] = HT_CHANNEL_CENTER;
            }
        }
        return OUTPUT_DATA_FAILSAFE;
    }

    if (age_us > stale_timeout_us) {
        return OUTPUT_DATA_STALE;
    }

    return OUTPUT_DATA_OK;
}
