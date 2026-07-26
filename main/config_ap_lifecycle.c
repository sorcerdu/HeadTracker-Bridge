#include "config_ap_lifecycle.h"

void config_ap_lifecycle_init(config_ap_lifecycle_t *lifecycle,
                              uint32_t now_ms,
                              uint32_t startup_window_ms,
                              uint32_t idle_timeout_ms)
{
    lifecycle->started_ms = now_ms;
    lifecycle->startup_window_ms = startup_window_ms;
    lifecycle->idle_timeout_ms = idle_timeout_ms;
    lifecycle->last_http_activity_ms = 0;
    lifecycle->has_http_activity = false;
}

void config_ap_lifecycle_mark_http_activity(config_ap_lifecycle_t *lifecycle,
                                            uint32_t now_ms)
{
    lifecycle->last_http_activity_ms = now_ms;
    lifecycle->has_http_activity = true;
}

bool config_ap_lifecycle_should_close(const config_ap_lifecycle_t *lifecycle,
                                      uint32_t now_ms,
                                      bool binding_active)
{
    if (binding_active) {
        return false;
    }

    if (!lifecycle->has_http_activity) {
        return (uint32_t)(now_ms - lifecycle->started_ms) >= lifecycle->startup_window_ms;
    }

    return (uint32_t)(now_ms - lifecycle->last_http_activity_ms) >= lifecycle->idle_timeout_ms;
}
