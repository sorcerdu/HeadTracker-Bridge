#ifndef ESPNOW_TX_PACER_H
#define ESPNOW_TX_PACER_H

#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>

typedef struct {
    atomic_uint in_flight;
    uint8_t max_in_flight;
} espnow_tx_pacer_t;

static inline void espnow_tx_pacer_init(espnow_tx_pacer_t *pacer,
                                        uint8_t max_in_flight)
{
    atomic_store(&pacer->in_flight, 0u);
    pacer->max_in_flight = max_in_flight == 0 ? 1 : max_in_flight;
}

static inline bool espnow_tx_pacer_try_send(espnow_tx_pacer_t *pacer)
{
    unsigned current = atomic_load(&pacer->in_flight);
    while (current < pacer->max_in_flight) {
        if (atomic_compare_exchange_weak(&pacer->in_flight,
                                         &current,
                                         current + 1u)) {
            return true;
        }
    }
    return false;
}

static inline void espnow_tx_pacer_on_done(espnow_tx_pacer_t *pacer)
{
    unsigned current = atomic_load(&pacer->in_flight);
    while (current > 0u) {
        if (atomic_compare_exchange_weak(&pacer->in_flight,
                                         &current,
                                         current - 1u)) {
            return;
        }
    }
}

static inline void espnow_tx_pacer_on_enqueue_failed(espnow_tx_pacer_t *pacer)
{
    espnow_tx_pacer_on_done(pacer);
}

static inline uint8_t espnow_tx_pacer_in_flight(const espnow_tx_pacer_t *pacer)
{
    return (uint8_t)atomic_load(&pacer->in_flight);
}

#endif /* ESPNOW_TX_PACER_H */
