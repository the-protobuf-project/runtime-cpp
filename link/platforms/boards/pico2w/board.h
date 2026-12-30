// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/board.h
 * The board "pico2w" (api.md section 7.1, board B): a Raspberry Pi Pico 2 W (RP2350,
 * Cortex-M33) with the Pico SDK. A board is pins, the nonce source and the build files,
 * nothing else. The drivers find this header as "board.h" through the include path of the
 * target tpp_link (tpp_link.cmake), and hand TPP_BOARD_NONCE to tpp_link_conn_begin as
 * the fallback of the nonce source (spec.md section 8.1). No allocation, no state, no
 * call into Link.
 *
 * COMPILES ONLY: nothing of this board has run on hardware. What only a board can
 * confirm:
 *  1. get_rand_32 of pico_rand (Pico SDK 2.3.1, pico/rand.h and rand.c, with the RP2350
 * defaults and no PICO_RAND_* override) is what the nonce reads. At every call it mixes
 * the 64-bit microsecond timer and the RP2350's TRNG (raw ring-oscillator samples: the
 * SDK switches the TRNG's checks and decorrelators off to stream them) into a 128-bit
 * xoroshiro128** state, each hashed by splitmix64. That state was seeded, on the first
 * call, from the TRNG, the timer and the bootrom's per-boot random number
 * (rom_get_boot_random). Not used on RP2350: the ring oscillator bits, a bus performance
 * counter, a hash of RAM and the board identifier. Whether those raw TRNG samples are
 * good entropy is the chip's claim, not checked here.
 *  2. The first call takes about a millisecond (the seed), later ones 10 to 20
 * microseconds, and pico_rand may be called from either core or an interrupt; the call
 * takes the SDK's rand spin lock briefly. The nonce is asked from the application's task,
 * once per link start.
 * @ingroup link_boards */
#ifndef TPP_LINK_PLATFORMS_BOARDS_PICO2W_BOARD_H_
#define TPP_LINK_PLATFORMS_BOARDS_PICO2W_BOARD_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The nonce source of this board, with the type of tpp_link_config.nonce. */
#define TPP_BOARD_NONCE tpp_board_nonce

/**
 * Four fresh bytes of get_rand_32, never 0; any task, either core. user is not used.
 * Returns 0, "no value now", only when the generator gave zero eight times in a row (the
 * first step of a conn then answers IO and asks again).
 */
uint32_t tpp_board_nonce(void *user);

/** A UART of a board: its number, its pins (-1: not used) and the baud rate. */
typedef struct tpp_board_uart {
    int32_t index;  ///< the Pico SDK's UART number (uart0 is 0, uart1 is 1)
    int32_t tx;     ///< the GPIO of transmit; -1: not used
    int32_t rx;     ///< the GPIO of receive; -1: not used
    uint32_t baud;  ///< bits per second
} tpp_board_uart;

/**
 * The UARTs of the board that board_config.h lists: uart1 on GP4 (TX) and GP5 (RX) by
 * default, uart0 (the SDK's console, GP0 and GP1) only when asked for; the array has one
 * unused entry after them.
 */
extern const tpp_board_uart tpp_board_uarts[];

/** How many entries of tpp_board_uarts are real. */
extern const uint32_t tpp_board_uart_count;

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_BOARDS_PICO2W_BOARD_H_ */
