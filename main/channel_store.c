#include "channel_store.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <limits.h>
#include <string.h>

static const char *TAG = "channel_store";

static channel_store_t s_store;
static SemaphoreHandle_t s_mutex;
static uint32_t s_update_count = 0;  /* BLE frame counter for rate measurement */

typedef struct {
    channel_update_cb_t cb;
    void *ctx;
} subscriber_t;

static subscriber_t s_subscribers[HT_MAX_SUBSCRIBERS];
static uint8_t s_num_subscribers;

void channel_store_init(void)
{
    s_mutex = xSemaphoreCreateMutex();
    assert(s_mutex != NULL);

    memset(&s_store, 0, sizeof(s_store));
    s_store.override_mask = 0xFFFF; /* all channels valid by default */
    s_store.has_data = false;
    s_store.last_update_us = 0;

    s_num_subscribers = 0;
    memset(s_subscribers, 0, sizeof(s_subscribers));

    ESP_LOGI(TAG, "Channel store initialized");
}

void channel_store_update(const uint16_t *channels, uint8_t count)
{
    if (channels == NULL || count == 0) {
        return;
    }

    uint8_t n = (count > HT_NUM_CHANNELS) ? HT_NUM_CHANNELS : count;

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    memcpy(s_store.channels, channels, n * sizeof(uint16_t));
    s_store.last_update_us = esp_timer_get_time();
    s_store.has_data = true;
    s_update_count++;

    /* Snapshot subscriber list under lock */
    uint8_t num_subs = s_num_subscribers;
    subscriber_t subs[HT_MAX_SUBSCRIBERS];
    memcpy(subs, s_subscribers, num_subs * sizeof(subscriber_t));

    xSemaphoreGive(s_mutex);

    /* Notify subscribers outside the lock to avoid deadlocks */
    for (uint8_t i = 0; i < num_subs; i++) {
        if (subs[i].cb != NULL) {
            subs[i].cb(channels, n, subs[i].ctx);
        }
    }
}

void channel_store_set_override_mask(uint16_t mask)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_store.override_mask = mask;
    xSemaphoreGive(s_mutex);
}

void channel_store_get(uint16_t *out_channels, uint8_t count)
{
    if (out_channels == NULL || count == 0) {
        return;
    }

    uint8_t n = (count > HT_NUM_CHANNELS) ? HT_NUM_CHANNELS : count;

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    for (uint8_t i = 0; i < n; i++) {
        if (s_store.override_mask & (1u << i)) {
            out_channels[i] = s_store.channels[i];
        } else {
            out_channels[i] = HT_CHANNEL_CENTER;
        }
    }

    xSemaphoreGive(s_mutex);
}

void channel_store_get_snapshot(uint16_t *out_channels,
                                uint8_t count,
                                bool *has_data,
                                int64_t *age_us)
{
    if (out_channels == NULL || count == 0) {
        return;
    }

    uint8_t n = (count > HT_NUM_CHANNELS) ? HT_NUM_CHANNELS : count;

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    for (uint8_t i = 0; i < n; i++) {
        if (s_store.override_mask & (1u << i)) {
            out_channels[i] = s_store.channels[i];
        } else {
            out_channels[i] = HT_CHANNEL_CENTER;
        }
    }

    bool local_has_data = s_store.has_data;
    int64_t local_age_us = INT64_MAX;
    if (local_has_data) {
        local_age_us = esp_timer_get_time() - s_store.last_update_us;
    }

    xSemaphoreGive(s_mutex);

    if (has_data) {
        *has_data = local_has_data;
    }
    if (age_us) {
        *age_us = local_age_us;
    }
}

bool channel_store_is_stale(int64_t timeout_us)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    if (!s_store.has_data) {
        xSemaphoreGive(s_mutex);
        return true;
    }

    int64_t now = esp_timer_get_time();
    int64_t elapsed = now - s_store.last_update_us;

    xSemaphoreGive(s_mutex);

    return (elapsed > timeout_us);
}

int channel_store_subscribe(channel_update_cb_t cb, void *ctx)
{
    if (cb == NULL) {
        return -1;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);

    if (s_num_subscribers >= HT_MAX_SUBSCRIBERS) {
        xSemaphoreGive(s_mutex);
        ESP_LOGW(TAG, "Max subscribers reached");
        return -1;
    }

    s_subscribers[s_num_subscribers].cb = cb;
    s_subscribers[s_num_subscribers].ctx = ctx;
    s_num_subscribers++;

    xSemaphoreGive(s_mutex);
    return 0;
}

uint32_t channel_store_get_update_count(void)
{
    return s_update_count;
}
