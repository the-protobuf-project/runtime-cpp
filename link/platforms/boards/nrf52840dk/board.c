// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/nrf52840dk/board.c
 * The board "nrf52840dk": the nonce over Zephyr's entropy driver and the UART table of
 * the devicetree; see board.h. COMPILES ONLY. What only a board can confirm:
 *  1. The devicetree of nrf52840dk/nrf52840 chooses zephyr,entropy = &rng
 * (dts/arm/nordic/nrf52840.dtsi), the RNG peripheral at 0x4000d000, driven by
 *     drivers/entropy/entropy_nrf5.c; it is ready when the application runs, and gives
 * bytes the controller of the Bluetooth stack shares.
 *  2. entropy_get_entropy waits for the generator (about 167 us a byte with the bias
 * correction on) and so is called from a thread only; an interrupt takes the isr call,
 * which answers what the pool holds and does not wait.
 *  3. The pins of tpp_board_uarts are -1: Zephyr keeps them in the pinctrl of the node,
 * and the port needs none. uart0 is the console of the DK.
 * @ingroup link_boards */
#include <stddef.h>
#include <stdint.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/entropy.h>
#include <zephyr/kernel.h>

#include "board.h"

/// The generator that the devicetree chooses (zephyr,entropy).
static const struct device *const kEntropy = DEVICE_DT_GET(DT_CHOSEN(zephyr_entropy));

/** Four bytes of the generator, or 0 when it has none now. @return the four bytes, or 0
 */
static uint32_t four_bytes(void) {
    uint32_t n = 0u;
    if (k_is_in_isr()) {
        return entropy_get_entropy_isr(kEntropy, (uint8_t *)&n, sizeof n, 0u) ==
                       (int)sizeof n
                   ? n
                   : 0u;
    }
    return entropy_get_entropy(kEntropy, (uint8_t *)&n, sizeof n) == 0 ? n : 0u;
}

uint32_t tpp_board_nonce(void *user) {
    (void)user;
    if (!device_is_ready(kEntropy)) {
        return 0u;
    }
    for (uint32_t tries = 0u; tries < 8u; tries++) {
        const uint32_t n = four_bytes();
        if (n != 0u) {
            return n;
        }
    }
    return 0u;
}

/** One entry per UART that the devicetree enables; the macro reads the node uartN. */
#define TPP_UART_ENTRY(n) {(n), -1, -1, DT_PROP(DT_NODELABEL(uart##n), current_speed)},

const tpp_board_uart tpp_board_uarts[] = {
#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(uart0))
    TPP_UART_ENTRY(0)
#endif
#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(uart1))
        TPP_UART_ENTRY(1)
#endif
            {-1, -1, -1, 0u}, /* never used: the count says how many above are real */
};

const uint32_t tpp_board_uart_count = ARRAY_SIZE(tpp_board_uarts) - 1u;
