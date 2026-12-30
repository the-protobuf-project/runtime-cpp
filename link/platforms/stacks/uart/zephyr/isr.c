// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/zephyr/isr.c The interrupt handler of the Zephyr UART
 * port (installed by zephyr.c): the only code that fills the receive ring and empties the
 * transmit ring. @ingroup link_stacks */
#include <stddef.h>
#include <stdint.h>

#include <zephyr/drivers/uart.h>

#include "link/platforms/stacks/uart/zephyr/state.h"

void tpp_zuart_isr(const struct device *dev, void *user) {
    tpp_zuart_slot *s = (tpp_zuart_slot *)user;
    uart_irq_update(
        dev); /* once per round: it caches the status that the calls below read */
    while (uart_irq_is_pending(dev) > 0) {
        const int err = uart_err_check(dev);
        if (err > 0) {
            s->line_error = err;
        }
        if (uart_irq_rx_ready(dev) > 0) {
            uint8_t *room = NULL;
            const uint32_t n = ring_buf_put_ptr(
                &s->rx, &room,
                0u); /* the contiguous room: the ring is not wrapped here */
            uint8_t sink[16];
            const int got = n > 0u ? uart_fifo_read(dev, room, (int)n)
                                   : uart_fifo_read(dev, sink, (int)sizeof sink);
            const uint32_t read = got > 0 ? (uint32_t)got : 0u;
            if (n == 0u) { /* the ring is full: the bytes are read, and lost, so that the
                              interrupt goes away */
                s->drops += read;
            } else {
                ring_buf_commit(&s->rx, read);
            }
            if (read > 0u) {
                (void)k_sem_give(&s->rx_sem);
            }
        }
        if (uart_irq_tx_ready(dev) > 0) {
            uint8_t *data = NULL;
            const uint32_t n = ring_buf_get_ptr(&s->tx, &data, 0u);
            if (n > 0u) {
                const int sent = uart_fifo_fill(dev, data, (int)n);
                ring_buf_consume(&s->tx, sent > 0 ? (uint32_t)sent : 0u);
            } else { /* nothing to send: stop the interrupt; a put that came meanwhile is
                        seen here and starts it again */
                uart_irq_tx_disable(dev);
                if (!ring_buf_is_empty(&s->tx)) {
                    uart_irq_tx_enable(dev);
                }
            }
        }
        uart_irq_update(dev);
    }
}
