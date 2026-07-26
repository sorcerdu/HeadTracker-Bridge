#include <assert.h>
#include <stdbool.h>

#include "espnow_tx_pacer.h"

static void allows_sends_until_in_flight_limit(void)
{
    espnow_tx_pacer_t pacer;
    espnow_tx_pacer_init(&pacer, 2);

    assert(espnow_tx_pacer_try_send(&pacer) == true);
    assert(espnow_tx_pacer_try_send(&pacer) == true);
    assert(espnow_tx_pacer_try_send(&pacer) == false);
}

static void callback_releases_in_flight_slot(void)
{
    espnow_tx_pacer_t pacer;
    espnow_tx_pacer_init(&pacer, 2);

    assert(espnow_tx_pacer_try_send(&pacer) == true);
    assert(espnow_tx_pacer_try_send(&pacer) == true);
    espnow_tx_pacer_on_done(&pacer);

    assert(espnow_tx_pacer_try_send(&pacer) == true);
}

static void failed_enqueue_does_not_consume_slot(void)
{
    espnow_tx_pacer_t pacer;
    espnow_tx_pacer_init(&pacer, 1);

    assert(espnow_tx_pacer_try_send(&pacer) == true);
    espnow_tx_pacer_on_enqueue_failed(&pacer);

    assert(espnow_tx_pacer_try_send(&pacer) == true);
}

static void release_is_safe_when_nothing_in_flight(void)
{
    espnow_tx_pacer_t pacer;
    espnow_tx_pacer_init(&pacer, 1);

    espnow_tx_pacer_on_done(&pacer);
    assert(espnow_tx_pacer_in_flight(&pacer) == 0);
}

int main(void)
{
    allows_sends_until_in_flight_limit();
    callback_releases_in_flight_slot();
    failed_enqueue_does_not_consume_slot();
    release_is_safe_when_nothing_in_flight();
    return 0;
}
