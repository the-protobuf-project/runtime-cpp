// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/esp-idf/esp_idf.c The UART port over ESP-IDF's UART
 * driver (component esp_driver_uart); the interface is stacks/uart/uart.h, the decisions
 * are noted where they are taken. @ingroup link_stacks */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "board.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "link/platforms/stacks/uart/esp-idf/state.h"
#include "link/platforms/stacks/uart/esp-idf/usb.h"
#include "link/platforms/stacks/uart/uart.h"
#include "board_config.h"
#include "tpp/link/codes.h"

/** The number in "uart<N>": 0..9 only (the S3 has three), no sign, nothing after. -1 for
 * anything else. @param name the name @return the number, or -1 */
static int port_of(const char *name) {
    if (strncmp(name, "uart", 4) != 0 || name[4] < '0' || name[4] > '9' ||
        name[5] != '\0') {
        return -1;
    }
    return name[4] - '0';
}

/** The row of tpp_board_uarts for UART number port, or NULL. @param port the UART number
 * @return the row, or NULL */
static const tpp_board_uart *row_of(int port) {
    for (uint32_t i = 0u; i < tpp_board_uart_count; i++) {
        if (tpp_board_uarts[i].index == port) {
            return &tpp_board_uarts[i];
        }
    }
    return NULL;
}

/** Install the driver of the row: raw 8N1, no flow control, the row's pins and baud, our
 * buffers and our event queue. IO with the error kept, or OK. @param s the state, which
 * receives the event queue and the error @param row the row of tpp_board_uarts @return
 * TPP_LINK_OK, or TPP_LINK_E_IO */
static int32_t install(tpp_esp_idf_state *s, const tpp_board_uart *row) {
    const uart_config_t config = {.baud_rate = (int)row->baud,
                                  .data_bits = UART_DATA_8_BITS,
                                  .parity = UART_PARITY_DISABLE,
                                  .stop_bits = UART_STOP_BITS_1,
                                  .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                                  .source_clk = UART_SCLK_DEFAULT};
    const uart_port_t port = (uart_port_t)row->index;
    esp_err_t err = uart_param_config(port, &config);
    if (err == ESP_OK) {
        err = uart_set_pin(
            port, (int)row->tx, (int)row->rx, UART_PIN_NO_CHANGE,
            UART_PIN_NO_CHANGE); /* -1 is UART_PIN_NO_CHANGE: a pin not used */
    }
    if (err == ESP_OK) {
        err = uart_driver_install(port, CONFIG_TPP_LINK_UART_RX_BUFFER,
                                  CONFIG_TPP_LINK_UART_TX_BUFFER,
                                  CONFIG_TPP_LINK_UART_EVENTS, &s->events, 0);
    }
    s->error = (int32_t)err;
    return err == ESP_OK ? TPP_LINK_OK : TPP_LINK_E_IO;
}

int32_t tpp_uart_open(tpp_uart *u, const char *name) {
    if (u == NULL || name == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    if (strcmp(name, TPP_ESP_IDF_USB_NAME) == 0) {
        tpp_esp_idf_state *usb = tpp_esp_idf_of(u);
        const int32_t got = tpp_esp_idf_usb_open(usb);
        if (got == TPP_LINK_OK) {
            usb->port = TPP_ESP_IDF_USB_HANDLE;
            usb->usb = 1u;
            usb->open = 1u;
            usb->owned = 1u;
        }
        return got;
    }
    const int port = port_of(name);
    const tpp_board_uart *row = port < 0 ? NULL : row_of(port);
    if (row == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_esp_idf_state *s = tpp_esp_idf_of(u);
    if (uart_is_driver_installed(
            (uart_port_t)port)) { /* the application's: adopt it, we would have to
                                     uninstall it to open it */
        s->error = (int32_t)ESP_ERR_INVALID_STATE;
        return TPP_LINK_E_IO;
    }
    const int32_t rc = install(s, row);
    if (rc != TPP_LINK_OK) {
        s->events = NULL;
        return rc;
    }
    s->port = (int8_t)port;
    s->open = 1u;
    s->owned = 1u;
    return TPP_LINK_OK;
}

int32_t tpp_uart_adopt(tpp_uart *u, int handle) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    size_t free_bytes = 0u;
    if (handle < 0 || handle >= (int)UART_NUM_MAX ||
        !uart_is_driver_installed((uart_port_t)handle) ||
        uart_get_tx_buffer_free_size((uart_port_t)handle, &free_bytes) != ESP_OK ||
        free_bytes == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* not installed, or no room in a TX buffer:
                                               with none, a write would block until sent
                                             */
    }
    tpp_esp_idf_state *s = tpp_esp_idf_of(u);
    s->port = (int8_t)handle;
    s->open = 1u;
    return TPP_LINK_OK;
}

void tpp_uart_close(tpp_uart *u) {
    if (u == NULL) {
        return;
    }
    tpp_esp_idf_state *s = tpp_esp_idf_of(u);
    if (s->open && s->usb != 0u) {
        tpp_esp_idf_usb_close(s);
    } else if (s->open && s->owned && uart_is_driver_installed((uart_port_t)s->port)) {
        const esp_err_t err = uart_driver_delete(
            (uart_port_t)s->port); /* only what open installed; deleting also frees the
                                      event queue */
        if (err != ESP_OK) {
            s->error = (int32_t)err;
        }
    }
    const int32_t error = s->error;
    memset(u, 0, sizeof *u);
    tpp_esp_idf_of(u)->error = error;
}

int tpp_uart_handle(const tpp_uart *u) {
    return (u != NULL && tpp_esp_idf_of_const(u)->open) ? tpp_esp_idf_of_const(u)->port
                                                        : -1;
}

int tpp_uart_error(const tpp_uart *u) {
    return u == NULL ? 0 : (int)tpp_esp_idf_of_const(u)->error;
}
