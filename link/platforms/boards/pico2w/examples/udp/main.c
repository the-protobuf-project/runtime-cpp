// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/examples/udp/main.c The pico2w board, UDP over the
   radio (optional target tpp_link_udp; the Pico SDK's licence for the radio allows it on
   Pico W family boards only): the radio and the Wi-Fi network are brought up by the
   application, then tpp_link_udp_connect and the loop of api.md section 7.1, in a
   FreeRTOS task. A build test: it compiles and links for the Pico 2 W and has never run
   on a board. The memory is static; Link allocates nothing. @ingroup link_boards */
#include <stdint.h>
#include <stdio.h>

#include "FreeRTOS.h"
#include "task.h"

#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"
#include "pico/cyw43_arch.h"

#define STACK_WORDS 2048u

static _Alignas(8) uint8_t g_memory[4096];
static const uint8_t g_codecs[1] = {TPP_LINK_CODEC_RAW};
static tpp_link_conn g_conn;
static StackType_t g_stack[STACK_WORDS];
static StaticTask_t g_task;

/* The configuration: raw payloads, two names; the unit is a datagram. */
static tpp_link_config make_config(void) {
    tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                           .max_packet = 244,
                           .mtu = TPP_HOST_UDP_MTU,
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

/** The task of the UDP link: starts the radio, joins Wi-Fi, opens the link and runs the
 * thermometer on it. */
static void link_task(void *arg) {
    (void)arg;
    if (cyw43_arch_init() != 0) {
        printf("radio init failed\n");
        vTaskDelete(NULL);
    }
    cyw43_arch_enable_sta_mode();
    if (cyw43_arch_wifi_connect_timeout_ms(TPP_EXAMPLE_WIFI_SSID,
                                           TPP_EXAMPLE_WIFI_PASSWORD,
                                           CYW43_AUTH_WPA2_AES_PSK, 30000) != 0) {
        printf("wifi connect failed\n");
        vTaskDelete(NULL);
    }
    const tpp_link_config cfg = make_config();
    const tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options),
                                      .bind_port = 4000};
    if (tpp_link_conn_memory_size(&cfg) <= sizeof g_memory &&
        tpp_link_udp_connect(&g_conn, TPP_EXAMPLE_PEER, &udp, &cfg, g_memory,
                             sizeof g_memory) == TPP_LINK_OK) {
        run(&g_conn);
    } else {
        printf("udp connect failed\n");
    }
    vTaskDelete(NULL);
}

/** Starts the task of the link and the scheduler; it never returns. */
int main(void) {
    (void)xTaskCreateStatic(link_task, "link-udp", STACK_WORDS, NULL, 2, g_stack,
                            &g_task);
    vTaskStartScheduler();
    for (;;) {}
}
