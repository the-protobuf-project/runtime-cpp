// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/esp32s3/board.h
 * The board "esp32s3" (api.md section 7.1, board A): an ESP32-S3 with ESP-IDF. A board is
 * pins, the nonce source and the build files, nothing else. The drivers find this header
 * as "board.h" through the include path of the component (boards/esp32s3/tpp_link), and
 * hand TPP_BOARD_NONCE to tpp_link_conn_begin as the fallback of the nonce source
 * (spec.md section 8.1). No allocation; the only state is one flag
 * (tpp_board_entropy_enable).
 *
 * What the nonce can and cannot know. esp_random (ESP-IDF 6.1.0, esp_random.h) returns
 * true random numbers only while Wi-Fi or Bluetooth is enabled, or while an entropy
 * source is on that the application started (bootloader_random_enable); the bootloader's
 * own source is off again when the application runs. ESP-IDF has no call that says "the
 * generator is fed now". This board therefore refuses (tpp_board_nonce returns 0) unless
 * it can see one of these:
 *  - the Bluetooth controller is enabled (esp_bt_controller_get_status; Kconfig
 * TPP_LINK_ENTROPY_BT, on by default where Bluetooth is built);
 *  - a Wi-Fi mode is set (esp_wifi_get_mode; Kconfig TPP_LINK_ENTROPY_WIFI, off by
 * default because it links Wi-Fi). A mode that is set is not a radio that is started:
 * ESP-IDF offers no public test for that, so this can be true a little before the radio
 * feeds the generator;
 *  - tpp_board_entropy_enable was called (the entropy source of the SAR ADC, for a
 * program with no radio);
 *  - the application promised it (Kconfig TPP_LINK_ENTROPY_ASSERTED): nothing is checked
 * then, and the promise is the application's. Not known to this board: whether the radio
 * is still on after the answer (it is looked at when the nonce is asked, once per link
 * start), whether a source that the application started by calling
 * bootloader_random_enable itself is on (say so with TPP_LINK_ENTROPY_ASSERTED), and the
 * quality of the generator beyond what Espressif documents. esp_random busy-waits for the
 * generator (on the S3 one byte every 1778 APB cycles, about 90 us a word), so ask from a
 * task, not an interrupt.
 * @ingroup link_boards */
#ifndef TPP_LINK_PLATFORMS_BOARDS_ESP32S3_BOARD_H_
#define TPP_LINK_PLATFORMS_BOARDS_ESP32S3_BOARD_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The nonce source of this board, with the type of tpp_link_config.nonce. */
#define TPP_BOARD_NONCE tpp_board_nonce

/**
 * Four fresh bytes of esp_random, never 0; any task. user is not used. Returns 0, "no
 * value now", when no source of entropy can be seen (see the top of this file; a build
 * with CONFIG_ESP_BRINGUP_BYPASS_RANDOM_SETTING always, because esp_random then gives a
 * fixed pattern), or when the generator gives zero eight times in a row: the first step
 * of a conn then answers IO and asks again, so start the radio and step again.
 * @param user not used @return four random bytes, or 0 when there is no value now
 */
uint32_t tpp_board_nonce(void *user);

/**
 * Starts the entropy source of the SAR ADC (ESP-IDF's bootloader_random_enable) so that
 * esp_random is true random with no radio, and records it so that tpp_board_nonce sees
 * it. Call it once, from one task, before the first step and before any radio, ADC or I2S
 * use; do not call it while Wi-Fi or Bluetooth is on. Calling it again does nothing.
 */
void tpp_board_entropy_enable(void);

/** Stops what tpp_board_entropy_enable started, as ESP-IDF requires before the radio or
 * the ADC is used; does nothing when it was not enabled. */
void tpp_board_entropy_disable(void);

/** A UART of a board: its number, its pins (-1: not used) and the baud rate. */
typedef struct tpp_board_uart {
    int32_t index;  ///< the UART number of ESP-IDF (UART_NUM_n)
    int32_t tx;     ///< the GPIO of transmit; -1: not used
    int32_t rx;     ///< the GPIO of receive; -1: not used
    uint32_t baud;  ///< bits per second
} tpp_board_uart;

/** The UARTs of the board that Kconfig lists (TPP_LINK_UART0, 1 and 2: UART1 only by
 * default); the array has one unused entry after them. */
extern const tpp_board_uart tpp_board_uarts[];

/** How many entries of tpp_board_uarts are real. */
extern const uint32_t tpp_board_uart_count;

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_BOARDS_ESP32S3_BOARD_H_ */
