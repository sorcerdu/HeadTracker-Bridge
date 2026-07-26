#ifndef CHANNEL_STORE_H
#define CHANNEL_STORE_H

#include <stdint.h>
#include <stdbool.h>

#define HT_NUM_CHANNELS     8
#define HT_CHANNEL_CENTER   1500
#define HT_MAX_SUBSCRIBERS  4

typedef void (*channel_update_cb_t)(const uint16_t *channels, uint8_t num_channels, void *ctx);

typedef struct {
    uint16_t channels[HT_NUM_CHANNELS];
    uint16_t override_mask;
    int64_t  last_update_us;
    bool     has_data;
} channel_store_t;

/**
 * Initialize the channel store. Must be called before any other channel_store function.
 */
void channel_store_init(void);

/**
 * Update channel data. Called by the frame decoder when a valid frame is received.
 * Notifies all subscribers after updating.
 */
void channel_store_update(const uint16_t *channels, uint8_t count);

/**
 * Set the override bitmask. Bit set (1) = channel is valid, bit cleared (0) = report center.
 */
void channel_store_set_override_mask(uint16_t mask);

/**
 * Get current channel values with override mask applied.
 * Channels whose override bit is cleared will report HT_CHANNEL_CENTER.
 */
void channel_store_get(uint16_t *out_channels, uint8_t count);

/**
 * Get channel values and freshness metadata with one lock acquisition.
 * age_us is set to INT64_MAX when no data has ever been received.
 */
void channel_store_get_snapshot(uint16_t *out_channels,
                                uint8_t count,
                                bool *has_data,
                                int64_t *age_us);

/**
 * Check if channel data is stale (no update received within timeout_us microseconds).
 * Returns true if stale or if no data has ever been received.
 */
bool channel_store_is_stale(int64_t timeout_us);

/**
 * Register a subscriber callback. Called on each channel_store_update().
 * Returns 0 on success, -1 if max subscribers reached.
 */
int channel_store_subscribe(channel_update_cb_t cb, void *ctx);

/**
 * Return the total number of BLE channel updates received since boot.
 * Used for measuring BLE data rate in status logs.
 */
uint32_t channel_store_get_update_count(void);

#endif /* CHANNEL_STORE_H */
