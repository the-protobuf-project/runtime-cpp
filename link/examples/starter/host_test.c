// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/host_test.c The host of the computer test: a C program
   with the generated files of the case starter_host. It opens a session with the device
   of the starter over UDP on 127.0.0.1 and runs the phases of host_phases.c and
   host_replays.c: readings, ConfigureReporting, ReplayReadings (in order, refused,
   cancelled, past its deadline). With -case bounds it runs the case of the starter README
   instead (host_bounds.c): the session, then twelve steps over the limits of the
   contract. Usage: starter_host_test [-case bounds] LOCAL_PORT REMOTE_PORT.   Exit code:
   0 every check passed; 1 a check failed or a time ran out; 2 usage; 4 the port is taken.
   @ingroup link_examples */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host.h"
#include "link.table.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"

#define MAX_PORT 65535ul
#define EXIT_USAGE 2
#define EXIT_PORT 4
#define LIMIT_MS 60000u
#define UNIT 244u
#define MEMORY_BYTES 8192u

static _Alignas(8) uint8_t g_memory[MEMORY_BYTES];
static host g_host;

/** Reads a port number from word; 0 when it is not one. */
static int port_of(const char *word, uint32_t *port) {
    char *end = NULL;
    unsigned long v = strtoul(word, &end, 10);
    if (end == word || *end != '\0' || v < 1ul || v > MAX_PORT) {
        return 0;
    }
    *port = (uint32_t)v;
    return 1;
}

/* Connects over UDP: 0, or the exit code. */
static int open_link(uint32_t local, uint32_t remote) {
    tpp_link_config cfg;
    tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options),
                                .bind_ip = "127.0.0.1", .bind_port = local, .mtu = UNIT};
    char address[32];
    int32_t rc = host_setup(&g_host, &cfg);
    if (rc != TPP_LINK_OK || tpp_link_conn_memory_size(&cfg) > sizeof g_memory) {
        return 1;
    }
    (void)snprintf(address, sizeof address, "127.0.0.1:%" PRIu32, remote);
    rc = tpp_link_udp_connect(&g_host.conn, address, &udp, &cfg, g_memory,
                              sizeof g_memory);
    if (rc == TPP_LINK_E_IO) {
        return EXIT_PORT;
    }
    return rc == TPP_LINK_OK && host_start(&g_host) == TPP_LINK_OK ? 0 : 1;
}

/* One turn: step, poll the service and step again while it did something; then the phase.
 * PHASE_DONE when the last one ended. */
static int turn(uint64_t *next_ms) {
    uint64_t now;
    do {
        now = tpp_os_now_ms();
        if (tpp_link_conn_step(&g_host.conn, now, next_ms) != TPP_LINK_OK) {
            return PHASE_FAIL;
        }
    } while (tpp_link_hub_poll(&g_host.hub, tpp_os_now_ms()) != 0);
    now = tpp_os_now_ms();
    if (g_host.lost) {
        (void)snprintf(g_host.why, sizeof g_host.why, "the session was lost");
        return PHASE_FAIL;
    }
    return host_phase(&g_host, now);
}

/** Runs the host test against the starter device over UDP; 0 when every phase passed. */
int main(int argc, char **argv) {
    uint32_t local = 0, remote = 0;
    uint64_t start, next_ms = 0;
    int rc;
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc == 5 && strcmp(argv[1], "-case") == 0 &&
        strcmp(argv[2], "bounds") == 0) { /* -case bounds, before the two ports */
        g_host.bounds = 1;
        argv += 2;
        argc -= 2;
    }
    if (argc != 3 || !port_of(argv[1], &local) || !port_of(argv[2], &remote)) {
        (void)fprintf(stderr, "usage: %s [-case bounds] LOCAL_PORT REMOTE_PORT\n",
                      argv[0]);
        return EXIT_USAGE;
    }
    printf("host: starter_host_test (C, runtime-cpp), UDP 127.0.0.1:%" PRIu32
           " to 127.0.0.1:%" PRIu32 "\n",
           local, remote);
    printf("host: table: %" PRIu32 " names, names digest 0x%08" PRIx32
           ", schema digest 0x%08" PRIx32 "\n",
           link_table.names_count, link_table.names_digest, link_table.schema_digest);
    rc = open_link(local, remote);
    if (rc != 0) {
        printf("host: %s\n", rc == EXIT_PORT ? "cannot bind the port" : "set-up failed");
        return rc;
    }
    start = tpp_os_now_ms();
    do {
        rc = turn(&next_ms);
        if (rc == PHASE_RUN) {
            (void)tpp_link_conn_wait(&g_host.conn, next_ms < tpp_os_now_ms() + 20u
                                                       ? next_ms
                                                       : tpp_os_now_ms() + 20u);
        }
    } while (rc == PHASE_RUN && tpp_os_now_ms() - start < LIMIT_MS);
    tpp_link_conn_close(&g_host.conn);
    if (rc == PHASE_RUN) {
        (void)snprintf(g_host.why, sizeof g_host.why, "not done within %u ms (phase %d)",
                       LIMIT_MS, g_host.phase);
    }
    if (rc != PHASE_DONE && g_host.bounds && g_host.phase == 1) {
        printf("host: FAILED in bounds step %d: %s\n", g_host.step + 1, g_host.why);
        return 1;
    }
    if (rc != PHASE_DONE) {
        printf("host: FAILED in phase %d: %s\n", g_host.phase, g_host.why);
        return 1;
    }
    if (g_host.bounds) {
        printf("host: bounds passed\n");
    } else {
        printf("host: all %d phases passed\n", HOST_PHASES);
    }
    return 0;
}
