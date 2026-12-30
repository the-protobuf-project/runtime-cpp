// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/nrf52840dk/board.h
 * The board "nrf52840dk" (api.md section 7.1, board C): the Nordic nRF52840 DK, a
 * Cortex-M4F, with Zephyr. A board is pins, the nonce source and the build files, nothing
 * else. The drivers find this header as "board.h" through the include path of the Zephyr
 * module (link/platforms/zephyr), and hand TPP_BOARD_NONCE to tpp_link_conn_begin as the
 * fallback of the nonce source (spec.md section 8.1). No allocation, no state; this
 * header includes nothing of Zephyr. COMPILES ONLY: nothing of this board has run on a
 * DK. What only a board can confirm is at the top of board.c.
 * @ingroup link_boards */
#ifndef TPP_LINK_PLATFORMS_BOARDS_NRF52840DK_BOARD_H_
#define TPP_LINK_PLATFORMS_BOARDS_NRF52840DK_BOARD_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The nonce source of this board, with the type of tpp_link_config.nonce. */
#define TPP_BOARD_NONCE tpp_board_nonce

/**
 * Four fresh bytes of the nRF52840's hardware random number generator, through Zephyr's
 * entropy driver (the device that the devicetree chooses as zephyr,entropy: node rng,
 * compatible nordic,nrf-rng; the call entropy_get_entropy, or entropy_get_entropy_isr,
 * never waiting, in an interrupt). Never 0; any thread or interrupt. user is not used.
 * Returns 0, "no value now", when the device is not ready, gives fewer bytes than asked,
 * fails, or gives zero eight times in a row: the first step of a conn then answers IO and
 * asks again.
 */
uint32_t tpp_board_nonce(void *user);

/** A UART of a board: its number, its pins (-1: not used) and the baud rate. */
typedef struct tpp_board_uart {
    int32_t index;  ///< N of the node label uartN of the devicetree
    int32_t tx;     ///< -1: the pins are those of the pinctrl of the node
    int32_t rx;     ///< -1: the pins are those of the pinctrl of the node
    uint32_t baud;  ///< bits per second: the node's current-speed
} tpp_board_uart;

/** The UARTs of the devicetree that are enabled (status "okay": uart0 always on the DK,
 * uart1 when the application's overlay enables it); one unused entry follows. */
extern const tpp_board_uart tpp_board_uarts[];

/** How many entries of tpp_board_uarts are real. */
extern const uint32_t tpp_board_uart_count;

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_BOARDS_NRF52840DK_BOARD_H_ */
