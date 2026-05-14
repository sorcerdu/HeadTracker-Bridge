#ifndef CRSF_OUTPUT_H
#define CRSF_OUTPUT_H

#include <stdint.h>
#include "driver/gpio.h"

/**
 * Initialize CRSF output on the specified UART TX pin.
 * Configures UART1 at 420000 baud, 8N1.
 */
void crsf_output_init(gpio_num_t tx_pin);

/**
 * Build and transmit a CRSF RC Channels Packed frame.
 * Maps HeadTracker channel values (1000-2000) to CRSF range (172-1811).
 * Channels beyond count (up to 16) are set to CRSF center (992).
 *
 * @param channels Array of HeadTracker channel values
 * @param count    Number of valid channels in the array (max 8)
 */
void crsf_output_update(const uint16_t *channels, uint8_t count);

/**
 * Stop CRSF output and release UART resources.
 */
void crsf_output_stop(void);

#endif /* CRSF_OUTPUT_H */
