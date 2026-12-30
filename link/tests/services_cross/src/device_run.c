// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/device_run.c The loop of the C device of the cross
 * test (device_run.h). @ingroup link_tests */
#include "device_run.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "link/drivers/udp/connect.h"

#define LIMIT_MS 30000u
#define UNIT 244u
#define MAX_PORT 65535ul
#define EXIT_USAGE 2
#define EXIT_TIMEOUT 3
#define EXIT_PORT 4

static _Alignas(8) uint8_t g_memory[16384];
static tpp_link_hub g_hub;
static tpp_link_conn g_conn;
static uint64_t g_started;
static int g_opened, g_lost;

/// The time at which the device started, in tpp_os_now_ms() units.
uint64_t device_run_started(void) {
    return g_started;
}

/* The application's own events; the hub calls it after the services. */
static void on_event(void *user, const tpp_link_event *e) {
    (void)user;
    if (e->code == TPP_LINK_EV_OPEN) {
        g_opened = 1;
    }
    if (e->code == TPP_LINK_EV_LOST) {
        g_lost = 1;
    }
}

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

/* Says what the session agreed on: the names the two tables have in common, and whether
 * the schemas are equal. Returns 1 once it did. */
static int announce(void) {
    tpp_link_peer_info info = {TPP_LINK_HEAD(tpp_link_peer_info)};
    if (tpp_link_get_peer_info(tpp_link_conn_link(&g_conn), &info) != TPP_LINK_OK) {
        return 0;
    }
    printf("device: session open: names agreed %" PRIu32 ", schemas equal %s\n",
           info.agreed_names, info.schemas_equal != 0u ? "true" : "false");
    return 1;
}

/* One turn: step the link, poll the services and step again while a poll did something,
 * then the application's tick and a last step. */
static void turn(const device_run_case *c, uint64_t *next_ms) {
    do {
        (void)tpp_link_conn_step(&g_conn, tpp_os_now_ms(), next_ms);
    } while (tpp_link_hub_poll(&g_hub, tpp_os_now_ms()) != 0);
    c->tick(tpp_os_now_ms());
    (void)tpp_link_conn_step(&g_conn, tpp_os_now_ms(), next_ms);
}

/** Opens the device's link on UDP from local to peer, with the table of the case; 0 when
 * it opened. */
static int setup(const device_run_case *c, uint32_t local, uint32_t peer) {
    tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                           .max_packet = UNIT,
                           .mtu = UNIT,
                           .channels = c->channels,
                           .max_message = c->max_message,
                           .rx_slots = 2,
                           .tx_slots = 2,
                           .max_calls = 4};
    tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options),
                                .bind_ip = "127.0.0.1", .bind_port = local, .mtu = UNIT};
    char address[32];
    int32_t rc;
    if (tpp_link_hub_on_event(&g_hub, on_event, NULL) != TPP_LINK_OK ||
        c->attach(&g_hub) != TPP_LINK_OK ||
        tpp_link_hub_fill(&g_hub, &cfg) != TPP_LINK_OK) {
        return 1;
    }
    if (tpp_link_conn_memory_size(&cfg) > sizeof g_memory) {
        return 1;
    }
    (void)snprintf(address, sizeof address, "127.0.0.1:%" PRIu32, peer);
    rc = tpp_link_udp_connect(&g_conn, address, &udp, &cfg, g_memory, sizeof g_memory);
    if (rc == TPP_LINK_E_IO) {
        return EXIT_PORT;
    }
    return rc == TPP_LINK_OK && c->use(tpp_link_conn_link(&g_conn)) == TPP_LINK_OK ? 0
                                                                                   : 1;
}

/// Runs the device of the case (device LOCAL_PORT PEER_PORT); the exit code of the
/// program (0 ok, 2 usage, 3 timeout, 4 port taken, 1 anything else).
int device_run(const device_run_case *c, int argc, char **argv) {
    uint32_t local = 0, peer = 0;
    uint64_t next_ms = 0;
    int rc, announced = 0;
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc != 3 || !port_of(argv[1], &local) || !port_of(argv[2], &peer)) {
        (void)fprintf(stderr, "usage: %s LOCAL_PORT PEER_PORT\n", argv[0]);
        return EXIT_USAGE;
    }
    g_started = tpp_os_now_ms();
    printf("device: services_cross_device (C, runtime-cpp), case %s, UDP port %" PRIu32
           " to %" PRIu32 "\n",
           c->name, local, peer);
    printf("device: table: %" PRIu32 " names, names digest 0x%08" PRIx32
           ", schema digest 0x%08" PRIx32 "\n",
           c->table->names_count, c->table->names_digest, c->table->schema_digest);
    rc = setup(c, local, peer);
    if (rc != 0) {
        printf("device: %s\n",
               rc == EXIT_PORT ? "cannot bind the port" : "set-up failed");
        return rc;
    }
    printf("device: listening\n");
    while (tpp_os_now_ms() - g_started < LIMIT_MS) {
        turn(c, &next_ms);
        if (g_opened && !announced) {
            announced = announce();
        }
        if (g_opened &&
            tpp_link_get_state(tpp_link_conn_link(&g_conn)) != TPP_LINK_STATE_OPEN) {
            break;
        }
        (void)tpp_link_conn_wait(&g_conn, tpp_os_now_ms() + 20u);
    }
    if (!g_opened ||
        tpp_link_get_state(tpp_link_conn_link(&g_conn)) == TPP_LINK_STATE_OPEN) {
        printf("device: TIMEOUT: %s within %u ms\n",
               g_opened ? "the host did not close the session" : "no session", LIMIT_MS);
        return EXIT_TIMEOUT;
    }
    printf("device: session closed%s\n", g_lost ? " (lost)" : "");
    c->summary();
    tpp_link_conn_close(&g_conn);
    return 0;
}
