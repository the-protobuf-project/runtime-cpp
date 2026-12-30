// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/uart/zephyr/state.h
 * The state of the Zephyr port of the UART port, shared by zephyr.c and io.c (not for the driver): what a tpp_uart holds, and the static slot of each UART that the
 * devicetree enables. The slots are the only memory the port owns: two ring buffers, a semaphore and counters each, sized by Kconfig; no heap.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_ZEPHYR_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_ZEPHYR_STATE_H_

#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/ring_buffer.h>

#include "link/platforms/stacks/uart/uart.h"

/** The memory of one UART that is open: the device, the two ring buffers (the interrupt puts into rx and gets from tx), the semaphore it gives when bytes came. */
typedef struct tpp_zuart_slot {
    const struct device *dev;                        ///< the UART of the devicetree
    struct ring_buf rx;                              ///< the received bytes: the interrupt puts, the thread gets (one producer and one consumer)
    struct ring_buf tx;                              ///< the bytes to send: the thread puts, the interrupt gets
    struct k_sem rx_sem;                             ///< given by the interrupt for the bytes it stored; limit 1
    volatile uint32_t drops;                         ///< bytes the interrupt read and dropped because rx was full
    volatile int32_t line_error;                     ///< the last non-zero uart_err_check: UART_ERROR_* bits, kept for tpp_uart_error
    volatile uint8_t in_use;                         ///< non-zero while a tpp_uart holds the slot
    uint8_t rx_mem[CONFIG_TPP_LINK_UART_RX_BUFFER];  ///< the memory of rx
    uint8_t tx_mem[CONFIG_TPP_LINK_UART_TX_BUFFER];  ///< the memory of tx
} tpp_zuart_slot;

/** What a tpp_uart holds. A zeroed one is closed (slot is NULL). */
typedef struct tpp_zuart_state {
    tpp_zuart_slot *slot;  ///< the slot while open
    int32_t error;         ///< an errno of the last failure of open (0: none); survives close
    int8_t index;          ///< N of "uart<N>", while open
} tpp_zuart_state;

_Static_assert(sizeof(tpp_zuart_state) <= TPP_UART_BYTES, "the state of the Zephyr UART port fits a tpp_uart");
_Static_assert(_Alignof(tpp_zuart_state) <= _Alignof(tpp_uart), "and is aligned for it");

/** The state of u. @param u the UART @return its state */
static inline tpp_zuart_state *tpp_zuart_of(tpp_uart *u) {
    return (tpp_zuart_state *)(void *)u->bytes;
}

/** The state of a UART that is not changed. @param u the UART @return its state */
static inline const tpp_zuart_state *tpp_zuart_of_const(const tpp_uart *u) {
    return (const tpp_zuart_state *)(const void *)u->bytes;
}

/** The interrupt handler of a slot's UART (zephyr.c installs it; it reads into rx, writes from tx). @param dev the UART @param slot its tpp_zuart_slot */
void tpp_zuart_isr(const struct device *dev, void *slot);

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_ZEPHYR_STATE_H_ */
