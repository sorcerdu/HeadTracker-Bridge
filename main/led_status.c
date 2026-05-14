#include "led_status.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static volatile led_state_t s_state = LED_STATE_SCANNING;

static void led_set_level(int on)
{
#ifdef CONFIG_HT_LED_ACTIVE_LOW
    gpio_set_level(CONFIG_HT_LED_GPIO, on ? 0 : 1);
#else
    gpio_set_level(CONFIG_HT_LED_GPIO, on ? 1 : 0);
#endif
}

static void led_task(void *arg)
{
    (void)arg;
    while (1) {
        switch (s_state) {
        case LED_STATE_SCANNING:
            led_set_level(1);
            vTaskDelay(pdMS_TO_TICKS(250));
            led_set_level(0);
            vTaskDelay(pdMS_TO_TICKS(250));
            break;
        case LED_STATE_CONNECTED:
            led_set_level(1);
            vTaskDelay(pdMS_TO_TICKS(100));
            break;
        case LED_STATE_DATA_LOSS:
            led_set_level(1);
            vTaskDelay(pdMS_TO_TICKS(500));
            led_set_level(0);
            vTaskDelay(pdMS_TO_TICKS(500));
            break;
        }
    }
}

void led_status_init(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << CONFIG_HT_LED_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    led_set_level(0);

    xTaskCreate(led_task, "led_task", 1024, NULL, 2, NULL);
}

void led_status_set(led_state_t state)
{
    s_state = state;
}
