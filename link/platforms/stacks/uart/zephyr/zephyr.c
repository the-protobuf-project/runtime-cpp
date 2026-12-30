// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/zephyr/zephyr.c
 * The UART port over Zephyr's interrupt-driven UART API (uart_irq_callback_user_data_set,
 * uart_irq_rx_enable, uart_irq_tx_enable, uart_fifo_read, uart_fifo_fill); the interface
 * is stacks/uart/uart.h. Why that API: the port must never block and must not lose bytes
 * while the application is busy elsewhere, so each UART has a receive ring that the
 * interrupt fills and a transmit ring that it drains, both static and sized by Kconfig
 * (no heap); polling (uart_poll_in) would lose bytes at 115200 baud between two steps and
 * the asynchronous API (uart_rx_enable) needs the application's buffers and has its own
 * rules about who owns them. This file: open, adopt, close, handle, error and the
 * interrupt. COMPILES ONLY on a nRF52840; nothing of it has run. What only a board can
 * confirm:
 *  1. The nrfx UARTE driver supports this API next to the console
 * (CONFIG_UART_INTERRUPT_DRIVEN, CONFIG_UART_<n>_INTERRUPT_DRIVEN, which it enables by
 * default) and calls the handler for received bytes and for a free transmitter;
 * uart_fifo_read and uart_fifo_fill may move fewer bytes than asked, which the handler
 * allows.
 *  2. A ring buffer with one producer and one consumer needs no lock (the interrupt and
 * one thread); sys/ring_buffer.h says so for free-running indices, not tested here.
 *  3. A UART has one interrupt handler: adopt takes it over from whoever had it, and
 * close leaves none. A UART that is the console (uart0 on the DK) can be opened, but its
 * console output and Link's bytes then share the line; open uart1 (enabled in the overlay
 * of the example) instead.
 *  4. Receive overruns, framing and parity errors are counted or kept (tpp_uart_error)
 * and not reported as IO: the bytes are lost and the link above recovers (CRC, COBS).
 *  5. uart_configure (8N1 at the board's baud) is only called with
 * CONFIG_UART_USE_RUNTIME_CONFIGURE; else the devicetree's settings stand, which the
 * board's table follows.
 * @ingroup link_stacks */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>

#include "board.h"
#include "link/platforms/stacks/uart/zephyr/state.h"
#include "tpp/link/codes.h"

/** The UARTs of the devicetree that are enabled, by their number: "uart<N>" is the node
 * label uartN. */
typedef struct known_uart {
    int index;                 ///< N of the node label uartN; -1 for the end
    const struct device *dev;  ///< its device
} known_uart;

/// The row of kKnown for the node label uartN.
#define KNOWN(n) {n, DEVICE_DT_GET(DT_NODELABEL(uart##n))},
/// The UARTs that the devicetree enables, then one row that is never used.
static const known_uart kKnown[] = {
#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(uart0))
    KNOWN(0)
#endif
#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(uart1))
        KNOWN(1)
#endif
#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(uart2))
            KNOWN(2)
#endif
#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(uart3))
                KNOWN(3)
#endif
                    {-1, NULL}, /* never used: keeps the array valid when no UART is
                                   enabled */
};
#define KNOWN_COUNT       \
    (ARRAY_SIZE(kKnown) - \
     1u)  ///< The UARTs of kKnown, without the row that is never used.

/// The slot of each UART of kKnown, in the same order.
static tpp_zuart_slot g_slots[KNOWN_COUNT];

/** The number in "uart<N>": 0..9 only, nothing after; -1 for anything else. @param name
 * the name @return the number, or -1 */
static int number_of(const char *name) {
    if (strncmp(name, "uart", 4) != 0 || name[4] < '0' || name[4] > '9' ||
        name[5] != '\0') {
        return -1;
    }
    return name[4] - '0';
}

/** The position of UART number n in kKnown, or -1. @param n the UART number @return the
 * position, or -1 */
static int position_of(int n) {
    for (size_t i = 0u; i < KNOWN_COUNT; i++) {
        if (kKnown[i].index == n) {
            return (int)i;
        }
    }
    return -1;
}

/** Takes the slot of UART number n for u and starts the interrupt; IO (the errno in the
 * state) or OK. configure: make it 8N1 at the board's baud. @param st the state of u,
 * which receives the slot or the errno @param n the UART number, one of kKnown
 * @param baud the baud of the board's row @param configure non-zero to make it 8N1 at
 * baud
 * @return TPP_LINK_OK, or TPP_LINK_E_IO */
static int32_t start(tpp_zuart_state *st, int n, uint32_t baud, int configure) {
    const int pos = position_of(n);
    tpp_zuart_slot *s = &g_slots[pos];
    if (s->in_use) {
        st->error = EBUSY;
        return TPP_LINK_E_IO;
    }
    if (!device_is_ready(kKnown[pos].dev)) {
        st->error = ENODEV;
        return TPP_LINK_E_IO;
    }
    if (configure && IS_ENABLED(CONFIG_UART_USE_RUNTIME_CONFIGURE)) {
        const struct uart_config cfg = {.baudrate = baud,
                                        .parity = UART_CFG_PARITY_NONE,
                                        .stop_bits = UART_CFG_STOP_BITS_1,
                                        .data_bits = UART_CFG_DATA_BITS_8,
                                        .flow_ctrl = UART_CFG_FLOW_CTRL_NONE};
        const int rc = uart_configure(kKnown[pos].dev, &cfg);
        if (rc != 0 &&
            rc != -ENOSYS) { /* ENOSYS: the driver keeps the devicetree's settings */
            st->error = -rc;
            return TPP_LINK_E_IO;
        }
    }
    s->dev = kKnown[pos].dev;
    ring_buf_init(&s->rx, sizeof s->rx_mem, s->rx_mem);
    ring_buf_init(&s->tx, sizeof s->tx_mem, s->tx_mem);
    (void)k_sem_init(&s->rx_sem, 0u, 1u);
    s->drops = 0u;
    s->line_error = 0;
    const int rc = uart_irq_callback_user_data_set(s->dev, tpp_zuart_isr, s);
    if (rc != 0) { /* ENOSYS or ENOTSUP: the driver has no interrupt API
                      (CONFIG_UART_INTERRUPT_DRIVEN) */
        st->error = -rc;
        return TPP_LINK_E_IO;
    }
    s->in_use = 1u;
    st->slot = s;
    st->index = (int8_t)n;
    uart_irq_rx_enable(s->dev);
    return TPP_LINK_OK;
}

/** The row of tpp_board_uarts for UART number n, or NULL; also NULL for a UART that the
 * port has no device for. @param n the UART number @return the row, or NULL */
static const tpp_board_uart *row_of(int n) {
    for (uint32_t i = 0u; i < tpp_board_uart_count; i++) {
        if (tpp_board_uarts[i].index == n && position_of(n) >= 0) {
            return &tpp_board_uarts[i];
        }
    }
    return NULL;
}

int32_t tpp_uart_open(tpp_uart *u, const char *name) {
    if (u == NULL || name == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    const int n = number_of(name);
    const tpp_board_uart *row = n < 0 ? NULL : row_of(n);
    if (row == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return start(tpp_zuart_of(u), n, row->baud, 1);
}

int32_t tpp_uart_adopt(tpp_uart *u, int handle) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    const tpp_board_uart *row = handle < 0 ? NULL : row_of(handle);
    if (row == NULL || g_slots[position_of(handle)].in_use) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* not a UART of the table, or already in use
                                             */
    }
    return start(tpp_zuart_of(u), handle, row->baud, 0) == TPP_LINK_OK
               ? TPP_LINK_OK
               : TPP_LINK_E_INVALID_ARGUMENT;
}

void tpp_uart_close(tpp_uart *u) {
    if (u == NULL) {
        return;
    }
    tpp_zuart_state *st = tpp_zuart_of(u);
    tpp_zuart_slot *s = st->slot;
    if (s != NULL) {
        uart_irq_rx_disable(s->dev);
        uart_irq_tx_disable(s->dev);
        (void)uart_irq_callback_user_data_set(
            s->dev, NULL, NULL); /* the UART has no handler of ours left */
        s->in_use = 0u;
    }
    const int32_t error = st->error;
    memset(u, 0, sizeof *u);
    tpp_zuart_of(u)->error = error;
}

int tpp_uart_handle(const tpp_uart *u) {
    return (u != NULL && tpp_zuart_of_const(u)->slot != NULL)
               ? tpp_zuart_of_const(u)->index
               : -1;
}

int tpp_uart_error(const tpp_uart *u) {
    if (u == NULL) {
        return 0;
    }
    const tpp_zuart_state *st = tpp_zuart_of_const(u);
    return st->slot != NULL && st->slot->line_error != 0 ? (int)st->slot->line_error
                                                         : (int)st->error;
}
