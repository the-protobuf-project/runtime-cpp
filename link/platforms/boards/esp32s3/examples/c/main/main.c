// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/esp32s3/examples/c/main/main.c The esp32s3 board, C: the C
   twins of the C++ example (tpp_link_udp_connect and tpp_link_serial_connect) and the
   application loop of api.md section 7.1 (step, then wait until the time step gave back).
   A build test: it compiles and links for the ESP32-S3 and has never run on a device. The
   UDP link runs in app_main, the serial link in a task of its own, because a link belongs
   to the task that waits for it. The memory is static; Link allocates nothing.
   @ingroup link_boards */
#include <stdint.h>
#include <stdio.h>

#include "board.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "link/drivers/serial/connect.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"

#define STACK_BYTES 6144u

static _Alignas(8) uint8_t g_udp_memory[4096];
static _Alignas(8) uint8_t g_serial_memory[4096];
static const uint8_t g_codecs[1] = {TPP_LINK_CODEC_RAW};
static tpp_link_conn g_udp;
static tpp_link_conn g_serial;
static StackType_t g_stack[STACK_BYTES];
static StaticTask_t g_task;

/* The configuration of both links: raw payloads, two names. mtu is the largest unit that
 * a transport may state. */
static tpp_link_config make_config(uint32_t mtu) {
    tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                           .max_packet = 244,
                           .mtu = mtu,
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
static void serial_task(void *arg) {
    (void)arg;
    const tpp_link_config cfg = make_config(TPP_HOST_PTY_DEFAULT_MTU);
    /* "uart1": the row of tpp_board_uarts that Kconfig lists (TPP_LINK_UART1) */
    if (tpp_link_conn_memory_size(&cfg) <= sizeof g_serial_memory &&
        tpp_link_serial_connect(&g_serial, "uart1", NULL, &cfg, g_serial_memory,
                                sizeof g_serial_memory) == TPP_LINK_OK) {
        run(&g_serial);
    } else {
        printf("serial connect failed\n");
    }
    vTaskDelete(NULL);
}

/** The entry point of ESP-IDF: starts the serial task and runs a UDP link. */
void app_main(void) {
    tpp_board_entropy_enable(); /* no radio here: the entropy source of the SAR ADC, so
                                   that the nonce of the board answers */
    (void)xTaskCreateStatic(serial_task, "link-serial", STACK_BYTES, NULL, 5, g_stack,
                            &g_task);
    const tpp_link_config cfg = make_config(TPP_HOST_UDP_MTU);
    const tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options),
                                      .bind_port = 4000};
    if (tpp_link_conn_memory_size(&cfg) > sizeof g_udp_memory ||
        tpp_link_udp_connect(&g_udp, "192.0.2.9:4001", &udp, &cfg, g_udp_memory,
                             sizeof g_udp_memory) != TPP_LINK_OK) {
        printf("udp connect failed\n");
        return;
    }
    run(&g_udp);
}
