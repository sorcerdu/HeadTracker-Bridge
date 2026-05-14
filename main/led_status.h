#ifndef LED_STATUS_H
#define LED_STATUS_H

typedef enum {
    LED_STATE_SCANNING,   /* 2Hz blink (250ms on/off) */
    LED_STATE_CONNECTED,  /* Solid on */
    LED_STATE_DATA_LOSS   /* 1Hz blink (500ms on/off) */
} led_state_t;

/**
 * Initialize the LED GPIO and start the LED task.
 */
void led_status_init(void);

/**
 * Set the current LED state. Thread-safe.
 */
void led_status_set(led_state_t state);

#endif /* LED_STATUS_H */
