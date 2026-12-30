// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/examples/serial/main.c The pico2w board, serial:
   tpp_link_serial_connect over "uart1" (GP4 transmit, GP5 receive:
   boards/pico2w/board_config.h) and the application loop of api.md section 7.1 (step,
   then wait until the time that step gave back), in a FreeRTOS task of its own, because a
   link belongs to the task that waits for it. A build test: it compiles and links for the
   Pico 2 W and has never run on a board. The memory is static; Link allocates nothing.
   @ingroup link_boards */
#include <stdint.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "link/drivers/serial/connect.h"
#include "link/platforms/os/os.h"

#define STACK_WORDS 1024u

static _Alignas(8) uint8_t g_memory[4096];
static const uint8_t g_codecs[1] = {TPP_LINK_CODEC_RAW};
static tpp_link_conn g_conn;
static StackType_t g_stack[STACK_WORDS];
static StaticTask_t g_task;

/* The configuration: raw payloads, two names. mtu is the largest unit that the transport
 * may state (a UART is a byte stream: the COBS frame of the stream binding). */
static tpp_link_config make_config(void) {
    tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                           .max_packet = 244,
                           .mtu = TPP_HOST_PTY_DEFAULT_MTU,
                           .channels = 3,
                           .max_message = 64,
                           .rx_slots = 1,
                           .tx_slots = 1,
                           .max_calls = 2,
                           .names_count = 2,
                           .names_digest = 0x7E31u,
                           .codecs = g_codecs,
                           .codecs_len = 1};
    return cfg;
}

/* The loop that is the same on every board: step moves the bytes and says when to come
 * back, wait sleeps until bytes may be there or that time. */
static void run(tpp_link_conn *conn) {
    for (;;) {
        uint64_t next = 0u;
        if (tpp_link_conn_step(conn, tpp_os_now_ms(), &next) != TPP_LINK_OK) {
            break;
        }
        (void)tpp_link_conn_wait(conn, next);
    }
    tpp_link_conn_close(conn);
}

/** The task of the serial link: opens it on uart1 and runs the thermometer on it. */
static void link_task(void *arg) {
    (void)arg;
    const tpp_link_config cfg = make_config();
    if (tpp_link_conn_memory_size(&cfg) <= sizeof g_memory &&
        tpp_link_serial_connect(&g_conn, "uart1", NULL, &cfg, g_memory,
                                sizeof g_memory) == TPP_LINK_OK) {
        run(&g_conn);
    } else {
        printf("serial connect failed\n");
    }
    vTaskDelete(NULL);
}

/** Starts the task of the link and the scheduler; it never returns. */
int main(void) {
    (void)xTaskCreateStatic(link_task, "link-serial", STACK_WORDS, NULL, 2, g_stack,
                            &g_task);
    vTaskStartScheduler();
    for (;;) {}
}
