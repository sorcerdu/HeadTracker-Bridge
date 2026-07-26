#include <assert.h>

#include "output_capabilities.h"

int main(void)
{
#ifdef HT_BOARD_ESP32UE
    assert(OUTPUT_CAPABILITY_PPM == 0);
    assert(output_capabilities_normalize_mode(OUTPUT_MODE_PPM) == OUTPUT_MODE_CRSF);
#else
    assert(OUTPUT_CAPABILITY_PPM == 1);
    assert(output_capabilities_normalize_mode(OUTPUT_MODE_PPM) == OUTPUT_MODE_PPM);
#endif
    assert(OUTPUT_CAPABILITY_CRSF == 1);
    assert(output_capabilities_normalize_mode(OUTPUT_MODE_CRSF) == OUTPUT_MODE_CRSF);
    return 0;
}
