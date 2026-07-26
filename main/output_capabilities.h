#ifndef OUTPUT_CAPABILITIES_H
#define OUTPUT_CAPABILITIES_H

#include "config_manager.h"

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#if defined(CONFIG_HT_BOARD_ESP32UE) || defined(HT_BOARD_ESP32UE)
#define OUTPUT_CAPABILITY_PPM 0
#else
#define OUTPUT_CAPABILITY_PPM 1
#endif

#define OUTPUT_CAPABILITY_CRSF 1

static inline output_mode_t output_capabilities_normalize_mode(output_mode_t mode)
{
    if (mode == OUTPUT_MODE_PPM && !OUTPUT_CAPABILITY_PPM) {
        return OUTPUT_MODE_CRSF;
    }
    return mode;
}

#endif /* OUTPUT_CAPABILITIES_H */
