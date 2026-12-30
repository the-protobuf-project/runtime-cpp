// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/board.c The board "pico2w": the nonce source over
 * get_rand_32 of pico_rand, and the UART table of board_config.h; see board.h.
 * @ingroup link_boards */
#include "board.h"
#include "board_config.h"

#include <stddef.h>

#include "pico/rand.h"

uint32_t tpp_board_nonce(void *user) {
    (void)user;
    for (uint32_t tries = 0u; tries < 8u; tries++) {
        const uint32_t n = get_rand_32();
        if (n != 0u) {
            return n;
        }
    }
    return 0u;
}

/** One entry per UART that board_config.h lists; the macro reads the symbols of UART n.
 */
#define TPP_UART_ENTRY(n)                                       \
    {(n), (TPP_PICO2W_UART##n##_TX), (TPP_PICO2W_UART##n##_RX), \
     (TPP_PICO2W_UART##n##_BAUD)}

const tpp_board_uart tpp_board_uarts[] = {
#if TPP_PICO2W_UART0
    TPP_UART_ENTRY(0),
#endif
#if TPP_PICO2W_UART1
    TPP_UART_ENTRY(1),
#endif
    {-1, -1, -1, 0u}, /* never used: the count says how many above are real */
};

const uint32_t tpp_board_uart_count = 0u
#if TPP_PICO2W_UART0
                                      + 1u
#endif
#if TPP_PICO2W_UART1
                                      + 1u
#endif
    ;
