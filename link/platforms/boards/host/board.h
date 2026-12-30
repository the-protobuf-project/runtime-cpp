// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/host/board.h
 * The board "host" (api.md section 7.1): a computer. A board is pins, the nonce source
 * and the build files, nothing else; this one has no pins and its nonce source is the
 * operating system's generator, read through /dev/urandom (getentropy is not used: QNX
 * lacks it). The drivers find this header as "board.h" through the include path that the
 * board's build files set, and hand TPP_BOARD_NONCE to tpp_link_conn_begin as the
 * fallback of the nonce source (spec.md section 8.1). No allocation, no globals, no
 * state.
 * @ingroup link_boards */
#ifndef TPP_LINK_PLATFORMS_BOARDS_HOST_BOARD_H_
#define TPP_LINK_PLATFORMS_BOARDS_HOST_BOARD_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The nonce source of this board, with the type of tpp_link_config.nonce. A board with
 * no real source defines it as NULL. */
#define TPP_BOARD_NONCE tpp_board_nonce

/**
 * Four fresh bytes of the operating system's random generator, never 0; any task or
 * thread. user is not used. Returns 0, "no value now", only when the generator cannot be
 * opened or read, or gives zero, eight times in a row: the first step of a conn then
 * answers IO and asks again. No descriptor is left open.
 */
uint32_t tpp_board_nonce(void *user);

/** A UART of a board: its number, its pins (-1: not used) and the baud rate. */
typedef struct tpp_board_uart {
    int32_t index;  ///< the number
    int32_t tx;     ///< the pin of transmit
    int32_t rx;     ///< the pin of receive
    uint32_t baud;  ///< bits per second
} tpp_board_uart;

/** The UARTs of the board; on a computer there are none (a path names a tty), so the
 * count is 0 and the array has one unused entry. */
extern const tpp_board_uart tpp_board_uarts[];

/** How many entries of tpp_board_uarts are real: 0 on host. */
extern const uint32_t tpp_board_uart_count;

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_BOARDS_HOST_BOARD_H_ */
