/* The byte moving of the esp-idf UART port: read, write and wait; opening and closing are in esp_idf.c. */
#include <stddef.h>
#include <stdint.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/uart/esp-idf/state.h"
#include "link/platforms/stacks/uart/uart.h"
#include "board_config.h"
#include "tpp/link/codes.h"

#define MAX_BLOCK_MS 10000u /* the longest block of one wait, so that a wait for ever still reads the clock now and then */

int32_t tpp_uart_read(tpp_uart *u, uint8_t *buf, uint32_t cap, uint32_t *len) {
    if (u == NULL || buf == NULL || cap == 0u || len == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    tpp_esp_idf_state *s = tpp_esp_idf_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    size_t have = 0u;
    if (!uart_is_driver_installed((uart_port_t)s->port) || uart_get_buffered_data_len((uart_port_t)s->port, &have) != ESP_OK) {
        s->error = (int32_t)ESP_ERR_INVALID_STATE; /* the driver was uninstalled under us */
        return TPP_LINK_E_IO;
    }
    if (have == 0u) {
        return TPP_LINK_OK;
    }
    /* A zero-tick read: the RX ring buffer is not waited for. It also gives up (-1) when another task is inside a read of this UART: nothing now. */
    const int n = uart_read_bytes((uart_port_t)s->port, buf, have < cap ? (uint32_t)have : cap, 0u);
    *len = n > 0 ? (uint32_t)n : 0u;
    return TPP_LINK_OK;
}

int32_t tpp_uart_write(tpp_uart *u, const uint8_t *data, uint32_t len, uint32_t *taken) {
    if (u == NULL || data == NULL || taken == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *taken = 0u;
    tpp_esp_idf_state *s = tpp_esp_idf_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    size_t room = 0u;
    if (!uart_is_driver_installed((uart_port_t)s->port) || uart_get_tx_buffer_free_size((uart_port_t)s->port, &room) != ESP_OK) {
        s->error = (int32_t)ESP_ERR_INVALID_STATE;
        return TPP_LINK_E_IO;
    }
    /* uart_write_bytes blocks for ever when the TX ring buffer lacks room, so never offer more than uart_get_tx_buffer_free_size says it takes
       (its bound already leaves the room for the driver's own item). We are the one writer; the driver only frees room meanwhile. */
    const uint32_t n = room < len ? (uint32_t)room : len;
    if (n == 0u) {
        return TPP_LINK_OK;
    }
    const int w = uart_write_bytes((uart_port_t)s->port, data, n);
    if (w < 0) {
        s->error = (int32_t)ESP_FAIL;
        return TPP_LINK_E_IO;
    }
    *taken = (uint32_t)w;
    return TPP_LINK_OK;
}

/* The ticks that cover ms milliseconds, rounded up (as os.c does), at least 1, at most MAX_BLOCK_MS. */
static TickType_t ticks_for(uint64_t ms) {
    const uint64_t capped = ms > MAX_BLOCK_MS ? MAX_BLOCK_MS : ms;
    const TickType_t ticks = (TickType_t)((capped * configTICK_RATE_HZ + 999u) / 1000u);
    return ticks == 0u ? 1u : ticks;
}

/* Sleep one block of at most rem_ms. A UART we installed sleeps on its driver's event queue, which the driver's interrupt feeds with an event for every
   chunk of received bytes (and for a break, an overflow, a parity or framing error): the task wakes when bytes arrive and not before. An adopted UART
   has no queue of ours (the application owns the queue its install made), so it sleeps CONFIG_TPP_LINK_UART_POLL_MS at a time and looks. */
static void sleep_block(const tpp_esp_idf_state *s, uint64_t rem_ms) {
    if (s->events != NULL) {
        uart_event_t event;
        (void)xQueueReceive(s->events, &event, ticks_for(rem_ms)); /* the event is only a reason to look at the ring buffer again */
        return;
    }
    const uint64_t slice = rem_ms < CONFIG_TPP_LINK_UART_POLL_MS ? rem_ms : (uint64_t)CONFIG_TPP_LINK_UART_POLL_MS;
    vTaskDelay(ticks_for(slice));
}

int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_esp_idf_state *s = tpp_esp_idf_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    for (;;) {
        size_t have = 0u;
        if (!uart_is_driver_installed((uart_port_t)s->port) || uart_get_buffered_data_len((uart_port_t)s->port, &have) != ESP_OK) {
            s->error = (int32_t)ESP_ERR_INVALID_STATE;
            return TPP_LINK_E_IO;
        }
        const uint64_t now = tpp_os_now_ms();
        if (have > 0u || now >= until_ms) {
            return TPP_LINK_OK;
        }
        sleep_block(s, until_ms - now); /* an event is not proof of bytes (stale, or an error): the loop looks at the buffer again */
    }
}

