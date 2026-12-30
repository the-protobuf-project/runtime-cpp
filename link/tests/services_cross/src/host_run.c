// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/host_run.c The loop of the C host of the cross
 * test (host_run.h). @ingroup link_tests */
#include "host_run.h"

#include <inttypes.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "link/drivers/udp/connect.h"

#define LIMIT_MS 30000u
#define UNIT 244u
#define MAX_PORT 65535ul
#define EXIT_MISMATCH 1
#define EXIT_USAGE 2
#define EXIT_TIMEOUT 3
#define EXIT_PORT 4

static _Alignas(8) uint8_t g_memory[16384];
static tpp_link_hub g_hub;
static tpp_link_conn g_conn;
static int g_opened, g_failed;
static uint32_t g_poll_every;
static uint64_t g_next_poll;

/// Prints a mismatch with the script (printf form) and marks the run as failed.
void host_run_mismatch(const char *format, ...) {
    va_list args;
    va_start(args, format);
    printf("host: MISMATCH: ");
    (void)vprintf(format, args);
    printf("\n");
    va_end(args);
    g_failed = 1;
}

/// Sets the time between two polls of the services, in ms (0: every turn).
void host_run_poll_every(uint32_t ms) {
    g_poll_every = ms;
}

/* The application's own events; the hub calls it after the services. */
static void on_event(void *user, const tpp_link_event *e) {
    (void)user;
    if (e->code == TPP_LINK_EV_OPEN) {
        g_opened = 1;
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
static int announce(uint32_t names) {
    tpp_link_peer_info info = {TPP_LINK_HEAD(tpp_link_peer_info)};
    if (tpp_link_get_peer_info(tpp_link_conn_link(&g_conn), &info) != TPP_LINK_OK) {
        return 0;
    }
    printf("host: session open: names agreed %" PRIu32 ", schemas equal %s\n",
           info.agreed_names, info.schemas_equal != 0u ? "true" : "false");
    if (info.agreed_names != names || info.schemas_equal == 0u) {
        host_run_mismatch("the session agreed on %" PRIu32 " names, not on %" PRIu32,
                          info.agreed_names, names);
    }
    return 1;
}

/* Is a poll due? The services are polled every g_poll_every ms: a long time makes a slow
 * consumer. */
static int poll_due(uint64_t now) {
    if (now < g_next_poll) {
        return 0;
    }
    g_next_poll = now + g_poll_every;
    return 1;
}

/* One turn: step the link, poll the services when a poll is due and step again while the
 * poll did something (a GRANT waits for the next step). */
static void turn(uint64_t *next_ms) {
    do {
        (void)tpp_link_conn_step(&g_conn, tpp_os_now_ms(), next_ms);
    } while (poll_due(tpp_os_now_ms()) &&
             tpp_link_hub_poll(&g_hub, tpp_os_now_ms()) != 0);
}

/** Opens the host's link on UDP from local to peer, with the table of the case; 0 when it
 * opened. */
static int setup(const host_run_case *c, uint32_t local, uint32_t peer) {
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

/* The loop: until the script is over, a check failed, the session was lost or the time is
 * up. Returns the exit code. */
static int loop(const host_run_case *c, uint64_t started) {
    uint64_t next_ms = 0;
    int announced = 0, over = 0;
    while (!g_failed && !over && tpp_os_now_ms() - started < LIMIT_MS) {
        turn(&next_ms);
        if (g_opened && !announced) {
            announced = announce(c->table->names_count);
        }
        if (g_opened &&
            tpp_link_get_state(tpp_link_conn_link(&g_conn)) != TPP_LINK_STATE_OPEN) {
            printf("host: session lost before the script was over\n");
            return EXIT_MISMATCH;
        }
        if (announced && !g_failed) {
            over = c->script(tpp_os_now_ms());
        }
        (void)tpp_link_conn_wait(&g_conn, tpp_os_now_ms() + 20u);
    }
    if (g_failed) {
        return EXIT_MISMATCH;
    }
    if (!over) {
        printf("host: TIMEOUT: %s within %u ms\n",
               g_opened ? "the script did not end" : "no session", LIMIT_MS);
    }
    return over ? 0 : EXIT_TIMEOUT;
}

/// Runs the host of the case (host LOCAL_PORT PEER_PORT); the exit code of the program (0
/// ok, 1 a check failed, 2 usage, 3 timeout, 4 port taken).
int host_run(const host_run_case *c, int argc, char **argv) {
    uint32_t local = 0, peer = 0;
    int rc;
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc != 3 || !port_of(argv[1], &local) || !port_of(argv[2], &peer)) {
        (void)fprintf(stderr, "usage: %s LOCAL_PORT PEER_PORT\n", argv[0]);
        return EXIT_USAGE;
    }
    printf("host: services_cross_host (C, runtime-cpp), case %s, UDP port %" PRIu32
           " to %" PRIu32 "\n",
           c->name, local, peer);
    printf("host: table: %" PRIu32 " names, names digest 0x%08" PRIx32
           ", schema digest 0x%08" PRIx32 "\n",
           c->table->names_count, c->table->names_digest, c->table->schema_digest);
    rc = setup(c, local, peer);
    if (rc != 0) {
        printf("host: %s\n", rc == EXIT_PORT ? "cannot bind the port" : "set-up failed");
        return rc;
    }
    rc = loop(c, tpp_os_now_ms());
    if (rc == 0) {
        printf("host: every member of every service used, link closed\n");
    }
    tpp_link_conn_close(&g_conn);
    return rc;
}
