// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/esp-idf/usb.h
 * The USB Serial/JTAG controller of the ESP32-S3 (the chip's own USB socket, a serial
 * port on the computer) as a line of the esp-idf UART port, under the name "usb".
 * esp_idf.c and io.c call these for a tpp_uart whose state says usb; the results are
 * those of stacks/uart/uart.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_ESP_IDF_USB_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_ESP_IDF_USB_H_

#include <stdint.h>

#include "link/platforms/stacks/uart/esp-idf/state.h"

/** The name that opens it. */
#define TPP_ESP_IDF_USB_NAME "usb"

/** The number tpp_uart_handle gives for it: none of a UART. */
#define TPP_ESP_IDF_USB_HANDLE 100

/** Installs the driver with the buffers of Kconfig. OK, or IO with the error kept (also
 * when the application installed it: the console on USB does). @param s the state @return
 * TPP_LINK_OK, or TPP_LINK_E_IO */
int32_t tpp_esp_idf_usb_open(tpp_esp_idf_state *s);
/** Deletes the driver that open installed. @param s the state */
void tpp_esp_idf_usb_close(tpp_esp_idf_state *s);
/** The bytes that are there now, at most cap. @param s the state @param buf receives the
 * bytes @param cap the room at buf @param len receives how many came @return TPP_LINK_OK,
 * or an error code of stacks/uart/uart.h */
int32_t tpp_esp_idf_usb_read(tpp_esp_idf_state *s, uint8_t *buf, uint32_t cap,
                             uint32_t *len);
/** Gives the driver's buffer what it has room for. With no computer listening the buffer
 * fills and nothing more is taken. @param s the state @param data the bytes to send
 * @param len how many there are @param taken receives how many the driver took @return
 * TPP_LINK_OK, or an error code of stacks/uart/uart.h */
int32_t tpp_esp_idf_usb_write(tpp_esp_idf_state *s, const uint8_t *data, uint32_t len,
                              uint32_t *taken);
/** Sleeps until a byte is there, a wake, or until_ms. @param s the state @param until_ms
 * the time of tpp_os_now_ms() to wait until @return TPP_LINK_OK, or an error code of
 * stacks/uart/uart.h */
int32_t tpp_esp_idf_usb_wait(tpp_esp_idf_state *s, uint64_t until_ms);

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_ESP_IDF_USB_H_ */
