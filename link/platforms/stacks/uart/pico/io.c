// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/pico/io.c The byte moving of the pico UART port:
 * read, write and wait; opening, closing and the interrupt are in pico_uart.c and dev.c.
 * @ingroup link_stacks */
#include <stddef.h>
#include <stdint.h>

#include "hardware/uart.h"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/uart/pico/state.h"
#include "tpp/link/codes.h"

/** Bytes in the receive ring that the task has not taken. @param d the device @return how
 * many */
static uint32_t rx_count(const tpp_pico_dev *d) {
    return atomic_load_explicit(&d->rx_head, memory_order_acquire) -
           atomic_load_explicit(&d->rx_tail, memory_order_relaxed);
}

int32_t tpp_uart_read(tpp_uart *u, uint8_t *buf, uint32_t cap, uint32_t *len) {
    if (u == NULL || buf == NULL || cap == 0u || len == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    tpp_pico_state *s = tpp_pico_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    tpp_pico_dev *d = s->dev;
    if (!s->owned) { /* adopted: the FIFO itself, as many bytes as it holds (32 at most)
                      */
        uart_inst_t *hw = UART_INSTANCE((uint)s->index);
        while (*len < cap && uart_is_readable(hw)) {
            buf[(*len)++] = (uint8_t)uart_get_hw(hw)->dr;
        }
        return TPP_LINK_OK;
    }
    uint32_t tail = atomic_load_explicit(&d->rx_tail, memory_order_relaxed);
    const uint32_t have = rx_count(d);
    const uint32_t n = have < cap ? have : cap;
    for (uint32_t i = 0u; i < n; i++) {
        buf[i] = d->rx[(tail + i) & (TPP_PICO_UART_RX_BYTES - 1u)];
    }
    tail += n;
    atomic_store_explicit(
        &d->rx_tail, tail,
        memory_order_release); /* the room is the interrupt's from here */
    *len = n;
    return TPP_LINK_OK;
}

int32_t tpp_uart_write(tpp_uart *u, const uint8_t *data, uint32_t len, uint32_t *taken) {
    if (u == NULL || data == NULL || taken == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *taken = 0u;
    tpp_pico_state *s = tpp_pico_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    tpp_pico_dev *d = s->dev;
    if (!s->owned) { /* adopted: what the FIFO has room for now (32 bytes when it is
                        empty) */
        uart_inst_t *hw = UART_INSTANCE((uint)s->index);
        while (*taken < len && uart_is_writable(hw)) {
            uart_get_hw(hw)->dr = data[(*taken)++];
        }
        return TPP_LINK_OK;
    }
    /* One writer (the task); the pump only consumes. A byte is put into the ring, then
     * the pump moves what the FIFO takes and switches the interrupt on for the rest. */
    const uint32_t head = atomic_load_explicit(&d->tx_head, memory_order_relaxed);
    const uint32_t used = head - atomic_load_explicit(&d->tx_tail, memory_order_acquire);
    const uint32_t room = TPP_PICO_UART_TX_BYTES - used;
    const uint32_t n = room < len ? room : len;
    for (uint32_t i = 0u; i < n; i++) {
        d->tx[(head + i) & (TPP_PICO_UART_TX_BYTES - 1u)] = data[i];
    }
    if (n != 0u) {
        atomic_store_explicit(&d->tx_head, head + n, memory_order_release);
        tpp_pico_dev_pump(d, s->index);
    }
    *taken = n;
    return TPP_LINK_OK;
}

int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_pico_state *s = tpp_pico_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    tpp_pico_dev *d = s->dev;
    for (;;) {
        const uint64_t now = tpp_os_now_ms();
        const int ready = s->owned ? rx_count(d) != 0u
                                   : uart_is_readable(UART_INSTANCE((uint)s->index));
        if (ready || now >= until_ms) {
            return TPP_LINK_OK;
        }
        uint64_t stop = until_ms;
        if (!s->owned && stop - now > TPP_PICO_UART_POLL_MS) {
            stop = now + TPP_PICO_UART_POLL_MS; /* no interrupt of ours wakes an adopted
                                                   UART: look again soon */
        }
        const int32_t woken = tpp_os_signal_wait(&d->signal, stop);
        if (woken < 0) {
            return TPP_LINK_E_IO; /* not the task that owns the signal */
        }
        if (woken == 1) {
            return TPP_LINK_OK; /* the receive interrupt or tpp_uart_wake: OK, with or
                                   without bytes (the caller reads and asks again) */
        }
    }
}

void tpp_uart_set_wake(tpp_uart *u, tpp_os_signal *wake) {
    (void)u;
    (void)wake; /* the device has a signal of its own: the one that wait sleeps on and the
                   receive interrupt wakes */
}

int32_t tpp_uart_wake(tpp_uart *u) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const tpp_pico_state *s = tpp_pico_of_const(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    tpp_os_signal_wake(&s->dev->signal); /* the FreeRTOS port tests for an interrupt:
                                            right in a task and in a handler */
    return TPP_LINK_OK;
}
