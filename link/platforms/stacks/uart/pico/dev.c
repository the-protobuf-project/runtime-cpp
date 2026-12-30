// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/pico/dev.c The interrupt side of the pico UART port:
 * the two static devices, their handlers, and the pump that moves the transmit ring into
 * the FIFO; see state.h. @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "hardware/irq.h"
#include "hardware/uart.h"
#include "link/platforms/stacks/uart/pico/state.h"

/// The device of UART 0 (one per UART of the RP2350; the rings are in .bss).
static tpp_pico_dev g_dev0;
static tpp_pico_dev g_dev1;  ///< The device of UART 1.

tpp_pico_dev *tpp_pico_dev_of(int index) {
    return index == 0 ? &g_dev0 : (index == 1 ? &g_dev1 : NULL);
}

int tpp_pico_dev_claim(tpp_pico_dev *d) {
    return atomic_exchange_explicit(&d->claimed, 1u, memory_order_acq_rel) == 0u;
}

void tpp_pico_dev_release(tpp_pico_dev *d) {
    memset(d, 0, sizeof *d); /* the zeroed device is free; the signal was deinitialised by
                                the caller */
}

/* Room in the FIFO and bytes in the ring: write them. One context at a time (the flag);
   the one that loses leaves its bytes to the one that holds it, which looks again after
   it lets go, so a byte put in between is never left with the transmit interrupt off. */
void tpp_pico_dev_pump(tpp_pico_dev *d, int index) {
    uart_inst_t *u = UART_INSTANCE((uint)index);
    uint32_t head, tail;
    int more;
    do {
        if (atomic_exchange_explicit(&d->pumping, 1u, memory_order_acquire) != 0u) {
            return;
        }
        head = atomic_load_explicit(&d->tx_head, memory_order_acquire);
        tail = atomic_load_explicit(&d->tx_tail, memory_order_relaxed);
        while (tail != head && uart_is_writable(u)) {
            uart_get_hw(u)->dr = d->tx[tail & (TPP_PICO_UART_TX_BYTES - 1u)];
            tail++;
        }
        atomic_store_explicit(&d->tx_tail, tail, memory_order_release);
        const int want = tail != head; /* bytes remain: the interrupt comes when the FIFO
                                          has drained below its level */
        uart_set_irqs_enabled(u, true, want != 0);
        atomic_store_explicit(&d->pumping, 0u, memory_order_release);
        head = atomic_load_explicit(&d->tx_head, memory_order_acquire);
        more = tail != head && (want == 0 || uart_is_writable(u));
    } while (more);
}

/** Receive: everything in the FIFO into the ring, then wake the waiter. A full ring drops
 * the byte and counts it. @param d the device @param index the UART number */
static void on_irq(tpp_pico_dev *d, int index) {
    uart_inst_t *u = UART_INSTANCE((uint)index);
    uint32_t head = atomic_load_explicit(&d->rx_head, memory_order_relaxed);
    const uint32_t tail = atomic_load_explicit(&d->rx_tail, memory_order_acquire);
    int got = 0;
    while (uart_is_readable(u)) {
        const uint8_t byte =
            (uint8_t)uart_get_hw(u)
                ->dr; /* the error bits above bit 7 are not looked at: a line error is a
                         bad frame, which Link's CRC finds */
        if (head - tail < TPP_PICO_UART_RX_BYTES) {
            d->rx[head & (TPP_PICO_UART_RX_BYTES - 1u)] = byte;
            head++;
            got = 1;
        } else {
            (void)atomic_fetch_add_explicit(&d->lost, 1u, memory_order_relaxed);
        }
    }
    uart_get_hw(u)->icr = UART_UARTICR_RTIC_BITS; /* the receive timeout is cleared by
                                                     this or by emptying the FIFO */
    atomic_store_explicit(&d->rx_head, head, memory_order_release);
    if (got != 0) {
        tpp_os_signal_wake_from_isr(&d->signal);
    }
    tpp_pico_dev_pump(d, index); /* the transmit side: refill the FIFO, or switch the
                                    transmit interrupt off */
}

/** The interrupt of UART0. */
static void on_irq0(void) {
    on_irq(&g_dev0, 0);
}

/** The interrupt of UART1. */
static void on_irq1(void) {
    on_irq(&g_dev1, 1);
}

int tpp_pico_dev_start(int index) {
    uart_inst_t *u = UART_INSTANCE((uint)index);
    const uint num = UART_IRQ_NUM(u);
    if (irq_get_exclusive_handler(num) != NULL || irq_has_shared_handler(num)) {
        return TPP_PICO_UART_E_IRQ; /* the application's handler: never replaced */
    }
    irq_set_exclusive_handler(num, index == 0 ? on_irq0 : on_irq1);
    uart_set_irqs_enabled(u, true, false);
    irq_set_enabled(num, true);
    return 0;
}

void tpp_pico_dev_stop(int index) {
    uart_inst_t *u = UART_INSTANCE((uint)index);
    const uint num = UART_IRQ_NUM(u);
    uart_set_irqs_enabled(u, false, false);
    irq_set_enabled(num, false);
    irq_remove_handler(num, index == 0 ? on_irq0 : on_irq1);
}
