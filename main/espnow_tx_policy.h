#ifndef ESPNOW_TX_POLICY_H
#define ESPNOW_TX_POLICY_H

#include <stdbool.h>
#include <stdint.h>

#define ESPNOW_TX_AP_PROBE_PERIOD_MS 1000u
#define ESPNOW_TX_RECENT_OK_MS       3000u

typedef struct {
    uint32_t last_probe_ms;
    bool has_probe;
} espnow_tx_ap_probe_t;

static inline void espnow_tx_ap_probe_init(espnow_tx_ap_probe_t *probe)
{
    probe->last_probe_ms = 0;
    probe->has_probe = false;
}

static inline bool espnow_tx_policy_link_recent_ok(uint32_t now_ms,
                                                   uint32_t last_ok_ms)
{
    return last_ok_ms != 0 &&
           (uint32_t)(now_ms - last_ok_ms) < ESPNOW_TX_RECENT_OK_MS;
}

static inline bool espnow_tx_policy_should_send(uint32_t now_ms,
                                                bool config_ap_enabled,
                                                bool link_recent_ok,
                                                espnow_tx_ap_probe_t *probe)
{
    if (!config_ap_enabled || link_recent_ok) {
        probe->has_probe = false;
        return true;
    }

    if (!probe->has_probe ||
        (uint32_t)(now_ms - probe->last_probe_ms) >= ESPNOW_TX_AP_PROBE_PERIOD_MS) {
        probe->last_probe_ms = now_ms;
        probe->has_probe = true;
        return true;
    }

    return false;
}

#endif /* ESPNOW_TX_POLICY_H */
