#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "config_ap_lifecycle.h"

static void unopened_window_closes_after_startup_timeout(void)
{
    config_ap_lifecycle_t lifecycle;
    config_ap_lifecycle_init(&lifecycle, 0, 120000, 120000);

    assert(config_ap_lifecycle_should_close(&lifecycle, 119999, false) == false);
    assert(config_ap_lifecycle_should_close(&lifecycle, 120000, false) == true);
}

static void http_activity_keeps_ap_open_until_idle_timeout(void)
{
    config_ap_lifecycle_t lifecycle;
    config_ap_lifecycle_init(&lifecycle, 0, 120000, 120000);
    config_ap_lifecycle_mark_http_activity(&lifecycle, 30000);

    assert(config_ap_lifecycle_should_close(&lifecycle, 149999, false) == false);
    assert(config_ap_lifecycle_should_close(&lifecycle, 150000, false) == true);
}

static void binding_protects_ap_from_idle_close(void)
{
    config_ap_lifecycle_t lifecycle;
    config_ap_lifecycle_init(&lifecycle, 0, 120000, 120000);
    config_ap_lifecycle_mark_http_activity(&lifecycle, 30000);

    assert(config_ap_lifecycle_should_close(&lifecycle, 180000, true) == false);
}

int main(void)
{
    unopened_window_closes_after_startup_timeout();
    http_activity_keeps_ap_open_until_idle_timeout();
    binding_protects_ap_from_idle_close();
    return 0;
}
