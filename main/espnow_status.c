#include "espnow_status.h"

const char *espnow_status_no_peer_hint(bool config_ap_enabled)
{
    if (config_ap_enabled) {
        return "no peer - open Web UI during startup AP window, then start ESP-NOW binding";
    }
    return "no peer - startup AP window closed; power-cycle and open Web UI within 120s to bind";
}
