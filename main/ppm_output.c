#include "ppm_output.h"
#include "channel_store.h"

#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

#include <string.h>

static const char *TAG = "ppm_output";

#define PPM_SEPARATOR_US    300
#define PPM_FRAME_PERIOD_US 22500
#define PPM_MAX_CHANNELS    HT_NUM_CHANNELS

static gpio_num_t ppm_gpio = GPIO_NUM_NC;
static bool ppm_running = false;
static gptimer_handle_t ppm_gptimer = NULL;

static portMUX_TYPE ppm_mux = portMUX_INITIALIZER_UNLOCKED;

/* Double-buffered pulse durations. ISR reads the active buffer and swaps to
 * pending data only at a frame boundary. */
static uint32_t pulse_buffers[2][PPM_MAX_CHANNELS * 2 + 2];
static volatile uint8_t active_buffer = 0;
static volatile uint8_t active_pulse_count = 0;
static volatile uint8_t pulse_index = 0;
static volatile bool pending_swap = false;
static uint8_t pending_buffer = 1;
static uint8_t pending_pulse_count = 0;

static void build_pulse_table_from_channels(const uint16_t *channels,
                                            uint8_t num_channels,
                                            uint32_t *out_durations,
                                            uint8_t *out_count)
{
    uint8_t idx = 0;
    uint32_t total_us = 0;
    uint8_t count = (num_channels > PPM_MAX_CHANNELS) ? PPM_MAX_CHANNELS : num_channels;

    for (int i = 0; i < count; i++) {
        uint16_t ch = channels[i];
        if (ch < 1000) ch = 1000;
        if (ch > 2000) ch = 2000;

        /* Separator high */
        out_durations[idx++] = PPM_SEPARATOR_US;
        total_us += PPM_SEPARATOR_US;

        /* Channel low */
        uint32_t low_us = ch - PPM_SEPARATOR_US;
        out_durations[idx++] = low_us;
        total_us += low_us;
    }

    /* Final separator high */
    out_durations[idx++] = PPM_SEPARATOR_US;
    total_us += PPM_SEPARATOR_US;

    /* Sync low */
    uint32_t sync_us = PPM_FRAME_PERIOD_US - total_us;
    if (sync_us < 4000) sync_us = 4000;
    out_durations[idx++] = sync_us;

    *out_count = idx;
}

static bool IRAM_ATTR ppm_alarm_cb(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx)
{
    /* Toggle GPIO */
    if (pulse_index % 2 == 0) {
        /* Even index = high (separator) */
        gpio_set_level(ppm_gpio, 1);
    } else {
        /* Odd index = low (channel or sync) */
        gpio_set_level(ppm_gpio, 0);
    }

    pulse_index++;
    if (pulse_index >= active_pulse_count) {
        pulse_index = 0;
        if (pending_swap) {
            portENTER_CRITICAL_ISR(&ppm_mux);
            active_buffer = pending_buffer;
            active_pulse_count = pending_pulse_count;
            pending_buffer = active_buffer ^ 1;
            pending_swap = false;
            portEXIT_CRITICAL_ISR(&ppm_mux);
        }
    }

    /* Set next alarm */
    gptimer_alarm_config_t alarm_config = {
        .alarm_count = edata->alarm_value + pulse_buffers[active_buffer][pulse_index],
        .flags.auto_reload_on_alarm = false,
    };
    gptimer_set_alarm_action(timer, &alarm_config);

    return false; /* No high-priority task woken */
}

void ppm_output_init(gpio_num_t pin)
{
    ppm_gpio = pin;

    /* Configure GPIO as output */
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    gpio_set_level(pin, 0);

    /* Initialize active pulse table to centered channels. */
    uint16_t center_channels[PPM_MAX_CHANNELS];
    for (int i = 0; i < PPM_MAX_CHANNELS; i++) {
        center_channels[i] = HT_CHANNEL_CENTER;
    }
    uint8_t initial_pulse_count = 0;
    build_pulse_table_from_channels(center_channels, PPM_MAX_CHANNELS,
                                    pulse_buffers[0],
                                    &initial_pulse_count);
    active_pulse_count = initial_pulse_count;
    pulse_index = 0;

    /* Create GPTimer at 1MHz (1µs resolution) */
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, /* 1µs per tick */
    };

    esp_err_t err = gptimer_new_timer(&timer_config, &ppm_gptimer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create GPTimer: %s", esp_err_to_name(err));
        return;
    }

    /* Register alarm callback */
    gptimer_event_callbacks_t cbs = {
        .on_alarm = ppm_alarm_cb,
    };
    gptimer_register_event_callbacks(ppm_gptimer, &cbs, NULL);

    /* Enable timer */
    gptimer_enable(ppm_gptimer);

    /* Set first alarm */
    gptimer_alarm_config_t alarm_config = {
        .alarm_count = pulse_buffers[active_buffer][0],
        .flags.auto_reload_on_alarm = false,
    };
    gptimer_set_alarm_action(ppm_gptimer, &alarm_config);

    /* Start timer */
    gptimer_start(ppm_gptimer);

    ppm_running = true;
    ESP_LOGI(TAG, "PPM output initialized on GPIO %d (GPTimer hardware)", pin);
}

void ppm_output_update(const uint16_t *channels, uint8_t count)
{
    if (!ppm_running) return;

    uint32_t next_durations[PPM_MAX_CHANNELS * 2 + 2];
    uint8_t next_count = 0;
    build_pulse_table_from_channels(channels, count, next_durations, &next_count);

    portENTER_CRITICAL(&ppm_mux);
    uint8_t target = active_buffer ^ 1;
    memcpy(pulse_buffers[target], next_durations, next_count * sizeof(uint32_t));
    pending_buffer = target;
    pending_pulse_count = next_count;
    pending_swap = true;
    portEXIT_CRITICAL(&ppm_mux);
}

void ppm_output_stop(void)
{
    if (ppm_running && ppm_gptimer) {
        gptimer_stop(ppm_gptimer);
        gptimer_disable(ppm_gptimer);
        gptimer_del_timer(ppm_gptimer);
        ppm_gptimer = NULL;
        ppm_running = false;
        gpio_set_level(ppm_gpio, 0);
        ESP_LOGI(TAG, "PPM output stopped");
    }
}
