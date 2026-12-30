// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/esp-idf/state.h
 * The state of the esp-idf port of the UART port, shared by esp_idf.c and io.c (not for
 * the driver).
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_ESP_IDF_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_ESP_IDF_STATE_H_

#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "link/platforms/stacks/uart/uart.h"

/** What a tpp_uart holds. A zeroed one is closed (open is 0). */
typedef struct tpp_esp_idf_state {
    /// the driver's event queue of a UART we installed (uart_driver_install made it),
    /// else NULL for an adopted UART
    QueueHandle_t events;
    /// the esp_err_t of the last failure (0: none); survives close
    int32_t error;
    /// the UART number, while open; TPP_ESP_IDF_USB_HANDLE for the USB line
    int8_t port;
    uint8_t usb;     ///< non-zero: the USB Serial/JTAG line (usb.c), not a UART
    uint8_t peek;    ///< usb: the byte that a wait took from the driver
    uint8_t peeked;  ///< usb: non-zero while peek holds one
    uint8_t open;    ///< non-zero while a UART is in use
    /// non-zero when open installed the driver, so that close deletes it
    uint8_t owned;
    /// non-zero from tpp_uart_wake to the wait it ends (a UART we installed: the flag is
    /// the proof, the marker event only wakes the sleeper)
    volatile uint8_t woken;
    /// the application's signal (tpp_uart_set_wake) for an adopted UART, which has no
    /// queue of ours, else NULL
    tpp_os_signal *wake;
} tpp_esp_idf_state;

_Static_assert(sizeof(tpp_esp_idf_state) <= TPP_UART_BYTES,
               "the state of the esp-idf UART port fits a tpp_uart");
_Static_assert(_Alignof(tpp_esp_idf_state) <= _Alignof(tpp_uart),
               "and is aligned for it");

/** The state of u. @param u the UART @return its state */
static inline tpp_esp_idf_state *tpp_esp_idf_of(tpp_uart *u) {
    return (tpp_esp_idf_state *)(void *)u->bytes;
}

/** The state of a UART that is not changed. @param u the UART @return its state */
static inline const tpp_esp_idf_state *tpp_esp_idf_of_const(const tpp_uart *u) {
    return (const tpp_esp_idf_state *)(const void *)u->bytes;
}

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_ESP_IDF_STATE_H_ */
