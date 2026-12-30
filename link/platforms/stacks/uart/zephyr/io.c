// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/zephyr/io.c The byte moving of the Zephyr UART port:
 * read, write and wait; opening, closing and the interrupt are in zephyr.c.
 * @ingroup link_stacks */
#include <stddef.h>
#include <stdint.h>

#include <zephyr/drivers/uart.h>

#include "link/platforms/os/os.h"
#include "link/platforms/stacks/uart/zephyr/state.h"
#include "tpp/link/codes.h"

/** The longest block of one wait, in ticks (far below what a timeout holds): a wait for
 * ever wakes now and then and looks at the clock. */
#define BLOCK_TICKS (1 << 30)

int32_t tpp_uart_read(tpp_uart *u, uint8_t *buf, uint32_t cap, uint32_t *len) {
    if (u == NULL || buf == NULL || cap == 0u || len == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    tpp_zuart_slot *s = tpp_zuart_of(u)->slot;
    if (s == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    *len = ring_buf_get(
        &s->rx, buf,
        cap); /* the interrupt is the one producer, this thread the one consumer */
    return TPP_LINK_OK;
}

int32_t tpp_uart_write(tpp_uart *u, const uint8_t *data, uint32_t len, uint32_t *taken) {
    if (u == NULL || data == NULL || taken == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *taken = 0u;
    tpp_zuart_slot *s = tpp_zuart_of(u)->slot;
    if (s == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    const uint32_t n =
        len == 0u ? 0u
                  : ring_buf_put(&s->tx, data,
                                 len); /* what the ring has room for: never waits */
    *taken = n;
    if (n > 0u) {
        uart_irq_tx_enable(s->dev); /* after the put: the interrupt that finds the ring
                                       empty looks again (zephyr.c) */
    }
    return TPP_LINK_OK;
}

int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_zuart_slot *s = tpp_zuart_of(u)->slot;
    if (s == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    for (;;) {
        const uint64_t now = tpp_os_now_ms();
        if (!ring_buf_is_empty(&s->rx) || now >= until_ms) {
            return TPP_LINK_OK;
        }
        k_timeout_t block = K_FOREVER;
        if (until_ms != UINT64_MAX) {
            const uint64_t ticks = k_ms_to_ticks_ceil64(until_ms - now);
            block = K_TICKS(ticks > (uint64_t)BLOCK_TICKS ? (k_ticks_t)BLOCK_TICKS
                                                          : (k_ticks_t)ticks);
        }
        if (k_sem_take(&s->rx_sem, block) == 0) {
            return TPP_LINK_OK; /* given for the bytes the interrupt stored, or by
                                   tpp_uart_wake: OK with or without bytes, the caller
                                   reads and asks again */
        }
    }
}

void tpp_uart_set_wake(tpp_uart *u, tpp_os_signal *wake) {
    (void)u;
    (void)wake; /* the slot has a semaphore of its own: the one that wait takes and the
                   receive interrupt gives */
}

int32_t tpp_uart_wake(tpp_uart *u) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_zuart_slot *s = tpp_zuart_of(u)->slot;
    if (s == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    k_sem_give(&s->rx_sem); /* limit 1: a wake with nobody waiting is kept, two end one
                               wait; valid in an interrupt */
    return TPP_LINK_OK;
}
