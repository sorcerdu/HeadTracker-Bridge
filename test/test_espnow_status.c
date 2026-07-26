#include <assert.h>
#include <string.h>

#include "espnow_status.h"

static void no_peer_hint_points_to_web_ui_while_ap_is_open(void)
{
    const char *hint = espnow_status_no_peer_hint(true);

    assert(strstr(hint, "open Web UI") != NULL);
    assert(strstr(hint, "startup AP window closed") == NULL);
}

static void no_peer_hint_points_to_reboot_after_ap_closes(void)
{
    const char *hint = espnow_status_no_peer_hint(false);

    assert(strstr(hint, "startup AP window closed") != NULL);
    assert(strstr(hint, "power-cycle") != NULL);
}

int main(void)
{
    no_peer_hint_points_to_web_ui_while_ap_is_open();
    no_peer_hint_points_to_reboot_after_ap_closes();
    return 0;
}
