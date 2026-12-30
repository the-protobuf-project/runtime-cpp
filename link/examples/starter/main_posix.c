// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/main_posix.c The starter device on a computer: the device
   of device.h over UDP on 127.0.0.1, the temperature of the ramp and the clock of the OS
   port. Usage: starter_device LOCAL_PORT REMOTE_PORT [SECONDS] It runs until SIGINT or
   SIGTERM, or for SECONDS when given, and says what it does in lines that begin with
   "device: ". Exit code: 0 it ran and stopped; 2 usage; 4 the port is taken; 1 anything
   else. @ingroup link_examples */
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>

#include "device.h"
#include "link.table.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"
#include "ramp.h"
#include "report.h"

#define MAX_PORT 65535ul
#define EXIT_USAGE 2
#define EXIT_PORT 4
#define MEMORY_BYTES 8192u

static _Alignas(8) uint8_t g_memory[MEMORY_BYTES];
static device g_device;
static tpp_link_conn g_conn;
static ramp g_ramp;
static volatile sig_atomic_t g_stop;

/** SIGINT and SIGTERM: asks the main loop to end. */
static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

/** The clock of the device: the OS port's milliseconds. */
static uint64_t clock_ms(void *user) {
    (void)user;
    return tpp_os_now_ms();
}

/** Parses word as a UDP port, 1 to MAX_PORT; 1 when it is one, else 0. */
static int port_of(const char *word, uint32_t *port) {
    char *end = NULL;
    unsigned long v = strtoul(word, &end, 10);
    if (end == word || *end != '\0' || v < 1ul || v > MAX_PORT) {
        return 0;
    }
    *port = (uint32_t)v;
    return 1;
}

/* Connects over UDP and starts the device; returns the exit code. */
static int open_link(uint32_t local, uint32_t remote) {
    device_config cfg = {.user = &g_ramp,
                         .now_ms = clock_ms,
                         .temperature = ramp_temperature,
                         .on_note = report_note,
                         .on_event = report_event};
    tpp_link_config link_cfg;
    tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options),
                                .bind_ip = "127.0.0.1", .bind_port = local,
                                .mtu = DEVICE_UNIT};
    char address[32];
    int32_t rc = device_setup(&g_device, &cfg, &link_cfg);
    if (rc != TPP_LINK_OK || tpp_link_conn_memory_size(&link_cfg) > sizeof g_memory) {
        return 1;
    }
    (void)snprintf(address, sizeof address, "127.0.0.1:%" PRIu32, remote);
    rc = tpp_link_udp_connect(&g_conn, address, &udp, &link_cfg, g_memory,
                              sizeof g_memory);
    if (rc == TPP_LINK_E_IO) {
        return EXIT_PORT;
    }
    return rc == TPP_LINK_OK && device_start(&g_device, &g_conn) == TPP_LINK_OK ? 0 : 1;
}

/** Runs the C starter device over UDP between two local ports, for SECONDS or until a
 * signal. */
int main(int argc, char **argv) {
    uint32_t local = 0, remote = 0, seconds = 0;
    uint64_t start, wake;
    int rc;
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 3 || argc > 4 || !port_of(argv[1], &local) || !port_of(argv[2], &remote) ||
        (argc == 4 && !port_of(argv[3], &seconds))) {
        (void)fprintf(stderr, "usage: %s LOCAL_PORT REMOTE_PORT [SECONDS]\n", argv[0]);
        return EXIT_USAGE;
    }
    printf("device: starter_device (C, runtime-cpp), UDP 127.0.0.1:%" PRIu32
           " to 127.0.0.1:%" PRIu32 "\n",
           local, remote);
    printf("device: table: %" PRIu32 " names, names digest 0x%08" PRIx32
           ", schema digest 0x%08" PRIx32 "\n",
           link_table.names_count, link_table.names_digest, link_table.schema_digest);
    (void)signal(SIGINT, on_signal);
    (void)signal(SIGTERM, on_signal);
    rc = open_link(local, remote);
    if (rc != 0) {
        printf("device: %s\n",
               rc == EXIT_PORT ? "cannot bind the port" : "set-up failed");
        return rc;
    }
    printf("device: listening\n");
    start = tpp_os_now_ms();
    while (!g_stop &&
           (seconds == 0u || tpp_os_now_ms() - start < (uint64_t)seconds * 1000u)) {
        (void)device_turn(&g_device, &wake);
        (void)tpp_link_conn_wait(&g_conn, wake);
    }
    tpp_link_conn_close(&g_conn);
    printf("device: stopped\n");
    return 0;
}
