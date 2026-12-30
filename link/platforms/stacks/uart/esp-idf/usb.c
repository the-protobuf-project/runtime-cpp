// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/esp-idf/usb.c The USB Serial/JTAG line of the esp-idf
   UART port (component esp_driver_usb_serial_jtag); see usb.h. The driver has no event
   queue and no public call that says how many bytes wait, so a wait takes one byte with a
   time limit and keeps it (peek) for the next read. @ingroup link_stacks */
#include "link/platforms/stacks/uart/esp-idf/usb.h"

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"
#include "driver/usb_serial_jtag.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "link/platforms/os/os.h"
#include "tpp/link/codes.h"

/** One write is all or nothing in the driver, so a long one goes in pieces of this size:
 * the size of a full-speed USB packet. */
#define PIECE 64u

int32_t tpp_esp_idf_usb_open(tpp_esp_idf_state *s) {
    if (usb_serial_jtag_is_driver_installed()) {
        s->error = (int32_t)ESP_ERR_INVALID_STATE;
        return TPP_LINK_E_IO;
    }
    usb_serial_jtag_driver_config_t config = {
        .tx_buffer_size = CONFIG_TPP_LINK_UART_TX_BUFFER,
        .rx_buffer_size = CONFIG_TPP_LINK_UART_RX_BUFFER};
    const esp_err_t err = usb_serial_jtag_driver_install(&config);
    s->error = (int32_t)err;
    return err == ESP_OK ? TPP_LINK_OK : TPP_LINK_E_IO;
}

void tpp_esp_idf_usb_close(tpp_esp_idf_state *s) {
    const esp_err_t err = usb_serial_jtag_driver_uninstall();
    if (err != ESP_OK) {
        s->error = (int32_t)err;
    }
}

int32_t tpp_esp_idf_usb_read(tpp_esp_idf_state *s, uint8_t *buf, uint32_t cap,
                             uint32_t *len) {
    uint32_t n = 0u;
    if (s->peeked != 0u) {
        buf[n++] = s->peek;
        s->peeked = 0u;
    }
    while (n < cap) { /* the ring buffer gives the bytes up to its end first, then those
                         at its start */
        const int got = usb_serial_jtag_read_bytes(&buf[n], cap - n, 0u);
        if (got <= 0) {
            break;
        }
        n += (uint32_t)got;
    }
    *len = n;
    return TPP_LINK_OK;
}

int32_t tpp_esp_idf_usb_write(tpp_esp_idf_state *s, const uint8_t *data, uint32_t len,
                              uint32_t *taken) {
    (void)s;
    uint32_t done = 0u;
    while (done < len) {
        const uint32_t n = len - done < PIECE ? len - done : PIECE;
        if (usb_serial_jtag_write_bytes(&data[done], n, 0u) <= 0) {
            break; /* no room now: the rest is offered again */
        }
        done += n;
    }
    *taken = done;
    return TPP_LINK_OK;
}

int32_t tpp_esp_idf_usb_wait(tpp_esp_idf_state *s, uint64_t until_ms) {
    for (;;) {
        const uint64_t now = tpp_os_now_ms();
        if (s->woken != 0u) {
            s->woken = 0u;
            return TPP_LINK_OK;
        }
        if (s->peeked != 0u || now >= until_ms) {
            return TPP_LINK_OK;
        }
        /* A wake sets a flag and cannot end the driver's own wait, so one sleep is at
         * most CONFIG_TPP_LINK_UART_POLL_MS (at least a tick). */
        const uint64_t rem = until_ms - now;
        const uint32_t ms = rem < CONFIG_TPP_LINK_UART_POLL_MS
                                ? (uint32_t)rem
                                : (uint32_t)CONFIG_TPP_LINK_UART_POLL_MS;
        const TickType_t ticks = pdMS_TO_TICKS(ms);
        if (usb_serial_jtag_read_bytes(&s->peek, 1u, ticks == 0u ? 1u : ticks) == 1) {
            s->peeked = 1u;
        }
    }
}
