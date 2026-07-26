#ifndef CONFIG_AP_LIFECYCLE_H
#define CONFIG_AP_LIFECYCLE_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t started_ms;
    uint32_t startup_window_ms;
    uint32_t idle_timeout_ms;
    uint32_t last_http_activity_ms;
    bool has_http_activity;
} config_ap_lifecycle_t;

void config_ap_lifecycle_init(config_ap_lifecycle_t *lifecycle,
                              uint32_t now_ms,
                              uint32_t startup_window_ms,
                              uint32_t idle_timeout_ms);

void config_ap_lifecycle_mark_http_activity(config_ap_lifecycle_t *lifecycle,
                                            uint32_t now_ms);

bool config_ap_lifecycle_should_close(const config_ap_lifecycle_t *lifecycle,
                                      uint32_t now_ms,
                                      bool binding_active);

#endif /* CONFIG_AP_LIFECYCLE_H */
