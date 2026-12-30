// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/pico/state.h
 * The state of the pico port of the UART port, shared by pico_uart.c, dev.c and io.c (not
 * for the driver). A tpp_uart holds only a small state; the rings of a UART that open set
 * up (interrupt driven) and the signal that wait sleeps on live in one static device per
 * UART of the chip, because 32 bytes of caller storage cannot hold them and Link
 * allocates nothing. A UART that adopt was given is polled and uses only the device's
 * signal.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_PICO_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_PICO_STATE_H_

#include <stdatomic.h>
#include <stdint.h>

#include "hardware/uart.h"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/uart/uart.h"

/** Bytes of the receive ring of a UART that open set up: a power of two, 16..32768
 * (-DTPP_PICO_UART_RX_BYTES=... changes it). */
#ifndef TPP_PICO_UART_RX_BYTES
#define TPP_PICO_UART_RX_BYTES 512u
#endif
/** Bytes of the transmit ring of a UART that open set up: a power of two, 16..32768. */
#ifndef TPP_PICO_UART_TX_BYTES
#define TPP_PICO_UART_TX_BYTES 512u
#endif
/** Milliseconds between looks at the FIFO of an adopted UART, which has no interrupt of
 * ours to wake wait. */
#ifndef TPP_PICO_UART_POLL_MS
#define TPP_PICO_UART_POLL_MS 2u
#endif

_Static_assert((TPP_PICO_UART_RX_BYTES & (TPP_PICO_UART_RX_BYTES - 1u)) == 0u &&
                   TPP_PICO_UART_RX_BYTES >= 16u,
               "the receive ring is a power of two");
_Static_assert((TPP_PICO_UART_TX_BYTES & (TPP_PICO_UART_TX_BYTES - 1u)) == 0u &&
                   TPP_PICO_UART_TX_BYTES >= 16u,
               "the transmit ring is a power of two");

/** The codes of tpp_uart_error: what made the latest open or adopt answer IO or
 * INVALID_ARGUMENT (0: none). */
enum {
    /// the UART is in use: the application enabled it, or another tpp_uart holds it
    TPP_PICO_UART_E_BUSY = 1,
    /// the UART's interrupt has a handler already (the application's: never replaced)
    TPP_PICO_UART_E_IRQ = 2,
    /// uart_init refused: the peripheral clock is not running
    TPP_PICO_UART_E_CLOCK = 3,
    TPP_PICO_UART_E_NOT_OPEN =
        4 /**< adopt: the UART is not enabled, so the application did not set it up */
};

/** A UART of the chip: the rings and the signal. Free-running indexes: head is written by
 * the producer, tail by the consumer, both modulo the ring size. */
typedef struct tpp_pico_dev {
    /// wait sleeps on it; the interrupt wakes it (the task that opened or adopted owns
    /// it)
    tpp_os_signal signal;
    /// receive ring, where the interrupt puts the next byte (the interrupt produces, the
    /// task consumes)
    atomic_uint rx_head;
    atomic_uint rx_tail; /**< receive ring, where the task takes the next byte */
    /// transmit ring, where the task puts the next byte (the task produces, the
    /// interrupt, or the task when the FIFO has room, consumes)
    atomic_uint tx_head;
    /// transmit ring, where the next byte for the FIFO is taken
    atomic_uint tx_tail;
    /// 1 while one context moves the transmit ring into the FIFO
    atomic_uint pumping;
    atomic_uint claimed; /**< 1 while a tpp_uart holds this UART */
    /// bytes dropped because the receive ring was full (kept for a debugger)
    atomic_uint lost;
    uint8_t rx[TPP_PICO_UART_RX_BYTES]; /**< receive ring */
    uint8_t tx[TPP_PICO_UART_TX_BYTES]; /**< transmit ring */
} tpp_pico_dev;

/** What a tpp_uart holds. A zeroed one is closed (open is 0). */
typedef struct tpp_pico_state {
    tpp_pico_dev *dev; /**< the device while open */
    /// TPP_PICO_UART_E_* of the last failure (0: none); survives close
    int32_t error;
    int8_t index; /**< the UART number, while open */
    uint8_t open; /**< non-zero while a UART is in use */
    /// non-zero when open set the UART up (rings and interrupt), so that close undoes it
    uint8_t owned;
} tpp_pico_state;

_Static_assert(sizeof(tpp_pico_state) <= TPP_UART_BYTES,
               "the state of the pico UART port fits a tpp_uart");
_Static_assert(_Alignof(tpp_pico_state) <= _Alignof(tpp_uart), "and is aligned for it");

/** The state of u. @param u the UART @return its state */
static inline tpp_pico_state *tpp_pico_of(tpp_uart *u) {
    return (tpp_pico_state *)(void *)u->bytes;
}

/** The state of a UART that is not changed. @param u the UART @return its state */
static inline const tpp_pico_state *tpp_pico_of_const(const tpp_uart *u) {
    return (const tpp_pico_state *)(const void *)u->bytes;
}

/** The device of UART number index (0 or 1), NULL for another number. @param index the
 * UART number @return the device, or NULL */
tpp_pico_dev *tpp_pico_dev_of(int index);

/** Claims the device for one tpp_uart; 0 when it is held already. @param d the device
 * @return 1 when it was claimed, 0 when it is held already */
int tpp_pico_dev_claim(tpp_pico_dev *d);

/** Gives the device back and zeroes it. @param d the device */
void tpp_pico_dev_release(tpp_pico_dev *d);

/** Installs the interrupt handler of UART number index and enables the receive interrupt;
 * 0 for success, else TPP_PICO_UART_E_IRQ. @param index the UART number @return 0, or
 * TPP_PICO_UART_E_IRQ */
int tpp_pico_dev_start(int index);

/** Disables the interrupts of UART number index and removes the handler that
 * tpp_pico_dev_start installed. @param index the UART number */
void tpp_pico_dev_stop(int index);

/** Moves what the transmit ring holds into the FIFO and enables the transmit interrupt
 * while bytes remain; any task or the interrupt. @param d the device @param index the
 * UART number */
void tpp_pico_dev_pump(tpp_pico_dev *d, int index);

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_PICO_STATE_H_ */
