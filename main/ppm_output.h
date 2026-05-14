#ifndef PPM_OUTPUT_H
#define PPM_OUTPUT_H

#include <stdint.h>
#include "driver/gpio.h"

/**
 * Initialize the PPM output on the specified GPIO pin.
 * Configures an RMT TX channel at 1µs resolution.
 */
void ppm_output_init(gpio_num_t pin);

/**
 * Update the PPM frame with new channel values.
 * Each channel value is a pulse width in microseconds (typically 1000-2000).
 * The frame is: 8 channel pulses (300µs high + variable low) + sync pulse to fill 22500µs.
 */
void ppm_output_update(const uint16_t *channels, uint8_t count);

/**
 * Stop PPM output and release RMT resources.
 */
void ppm_output_stop(void);

#endif /* PPM_OUTPUT_H */
