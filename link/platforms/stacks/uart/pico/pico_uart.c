// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/pico/pico_uart.c The UART port over the Pico SDK's
 * UART (hardware_uart); the interface is stacks/uart/uart.h, the decisions are noted
 * where they are taken. See io.c and dev.c.
 *
 * COMPILES ONLY: nothing of this port has run on a board. What only a board can confirm:
 *  1. uart_init, then uart_set_irqs_enabled with RX on, gives an interrupt for four bytes
 * in the FIFO or for the receive timeout (32 bit periods of silence), as the SDK's
 * comment says; the handler empties the FIFO into a ring of TPP_PICO_UART_RX_BYTES, so a
 * 32-byte FIFO is enough while an interrupt is served within about 2 ms at 115200 baud. A
 * flash write of the SDK or a long critical section can exceed that: the byte is then
 * lost (counted in the device, not reported).
 *  2. The interrupt handler runs on the core that called open (irq_set_enabled is per
 * core), and wakes the waiter with tpp_os_signal_wake_from_isr, which needs the interrupt
 * to be at or below configMAX_SYSCALL_INTERRUPT_PRIORITY (the SDK's default priority 0x80
 * is, with the FreeRTOS port's setting of 16).
 *  3. The transmit interrupt (level 1/8) fires when the FIFO drops to that level after
 * tpp_pico_dev_pump set it, and a byte put in while another context pumps is not left
 * behind (the pump looks again after it lets go). The first pump after an idle line
 * writes the FIFO directly and never relies on the interrupt.
 *  4. wait belongs to the task that called open or adopt (its task notification is the
 * signal, as in os.c); another task gets IO. An adopted UART has no interrupt of ours, so
 * wait looks at its FIFO every TPP_PICO_UART_POLL_MS: with a 32-byte FIFO the application
 * must keep the line slow enough or read often.
 *  5. The application's own stdio on uart0 is the application's business: the default
 * table lists uart1 only, and open refuses a UART that is enabled already.
 * @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "board.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "link/platforms/stacks/uart/pico/state.h"
#include "tpp/link/codes.h"

/** The number in "uart<N>": 0 or 1 only, no sign, nothing after. -1 for anything else.
 * @param name the name @return the number, or -1 */
static int index_of(const char *name) {
    if (strncmp(name, "uart", 4) != 0 || (name[4] != '0' && name[4] != '1') ||
        name[5] != '\0') {
        return -1;
    }
    return name[4] - '0';
}

/** The row of tpp_board_uarts for UART number index, or NULL. @param index the UART
 * number @return the row, or NULL */
static const tpp_board_uart *row_of(int index) {
    for (uint32_t i = 0u; i < tpp_board_uart_count; i++) {
        if (tpp_board_uarts[i].index == index) {
            return &tpp_board_uarts[i];
        }
    }
    return NULL;
}

/** Claim the device and bring the UART up as the row says: raw 8N1, FIFOs on, the pins,
 * our interrupt. The error of a failure is kept and nothing stays done. @param s the
 * state, which keeps the error @param d the device of the UART @param row the row of
 * tpp_board_uarts @return TPP_LINK_OK, or TPP_LINK_E_IO */
static int32_t bring_up(tpp_pico_state *s, tpp_pico_dev *d, const tpp_board_uart *row) {
    uart_inst_t *u = UART_INSTANCE((uint)row->index);
    if (!tpp_pico_dev_claim(d)) {
        s->error =
            TPP_PICO_UART_E_BUSY; /* held by another tpp_uart: not ours to release */
        return TPP_LINK_E_IO;
    }
    if (uart_is_enabled(u)) {
        s->error = TPP_PICO_UART_E_BUSY; /* the application's UART: adopt it, open would
                                            reset it */
        goto fail_claimed;
    }
    if (tpp_os_signal_init(&d->signal) != TPP_LINK_OK) {
        s->error = TPP_PICO_UART_E_BUSY; /* no scheduler, or an interrupt: no task owns
                                            the wait */
        goto fail_claimed;
    }
    if (uart_init(u, (uint)row->baud) == 0u) {
        s->error = TPP_PICO_UART_E_CLOCK;
        goto fail_signal;
    }
    if (tpp_pico_dev_start(row->index) != 0) {
        s->error = TPP_PICO_UART_E_IRQ;
        uart_deinit(u);
        goto fail_signal;
    }
    if (row->tx >= 0) {
        gpio_set_function((uint)row->tx, UART_FUNCSEL_NUM(u, (uint)row->tx));
    }
    if (row->rx >= 0) {
        gpio_set_function((uint)row->rx, UART_FUNCSEL_NUM(u, (uint)row->rx));
    }
    return TPP_LINK_OK;
fail_signal:
    tpp_os_signal_deinit(&d->signal);
fail_claimed:
    tpp_pico_dev_release(d);
    return TPP_LINK_E_IO;
}

int32_t tpp_uart_open(tpp_uart *u, const char *name) {
    if (u == NULL || name == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    const int index = index_of(name);
    const tpp_board_uart *row = index < 0 ? NULL : row_of(index);
    if (row == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_pico_state *s = tpp_pico_of(u);
    tpp_pico_dev *d = tpp_pico_dev_of(index);
    const int32_t rc = bring_up(s, d, row);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    s->dev = d;
    s->index = (int8_t)index;
    s->open = 1u;
    s->owned = 1u;
    return TPP_LINK_OK;
}

int32_t tpp_uart_adopt(tpp_uart *u, int handle) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    tpp_pico_dev *d = tpp_pico_dev_of(handle);
    if (d == NULL || !uart_is_enabled(UART_INSTANCE((uint)handle))) {
        tpp_pico_of(u)->error =
            TPP_PICO_UART_E_NOT_OPEN; /* not a UART of this chip, or the application did
                                         not set it up */
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!tpp_pico_dev_claim(d)) {
        tpp_pico_of(u)->error = TPP_PICO_UART_E_BUSY;
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_os_signal_init(&d->signal) != TPP_LINK_OK) {
        tpp_pico_dev_release(d);
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_pico_state *s = tpp_pico_of(u);
    s->dev = d;
    s->index = (int8_t)handle;
    s->open = 1u;
    return TPP_LINK_OK;
}

void tpp_uart_close(tpp_uart *u) {
    if (u == NULL) {
        return;
    }
    tpp_pico_state *s = tpp_pico_of(u);
    if (s->open) {
        if (s->owned) { /* only what open set up: the interrupt, the UART and its pins; an
                           adopted UART is left as the application had it */
            const tpp_board_uart *row = row_of(s->index);
            tpp_pico_dev_stop(s->index);
            uart_deinit(UART_INSTANCE((uint)s->index));
            if (row != NULL && row->tx >= 0) {
                gpio_set_function((uint)row->tx, GPIO_FUNC_NULL);
            }
            if (row != NULL && row->rx >= 0) {
                gpio_set_function((uint)row->rx, GPIO_FUNC_NULL);
            }
        }
        tpp_os_signal_deinit(&s->dev->signal);
        tpp_pico_dev_release(s->dev);
    }
    const int32_t error = s->error;
    memset(u, 0, sizeof *u);
    tpp_pico_of(u)->error = error;
}

int tpp_uart_handle(const tpp_uart *u) {
    return (u != NULL && tpp_pico_of_const(u)->open) ? tpp_pico_of_const(u)->index : -1;
}

int tpp_uart_error(const tpp_uart *u) {
    return u == NULL ? 0 : (int)tpp_pico_of_const(u)->error;
}
