// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/host_link.c The link of updates_onelink_host (host_link.h): the
 * memory of the link, the updates host and the Thermometer, their set-up on a Link over
 * UDP on 127.0.0.1, and the steps of the link at the OS clock. @ingroup updates_onelink
 */
#include "host_link.h"

#include <inttypes.h>
#include <stdio.h>

#include "link.table.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"
#include "tpp/link_hub.h"

/** The largest unit of the UDP link, in bytes. */
#define UNIT 244u

/** @{ */ static _Alignas(8) uint8_t g_link_mem[16384], g_host_mem[16384],
    g_thermo_mem[2048];
/**< the memory of the link, the updates host and the Thermometer */ /** @} */
/// the host side of the Thermometer
static thermo_host *g_thermo;
/// the hub of the services
static tpp_link_hub g_hub;
static tpp_link_conn g_conn; /**< the UDP link */

/** One step of the host's link and hub at the OS clock, then a wait of at most 5 ms;
 * *now_ms is the time after it. @param user not used @param now_ms the time after the
 * step @return OK */
static int32_t io_step(void *user, uint64_t *now_ms) {
    uint64_t next = 0u, now = tpp_os_now_ms();
    (void)user;
    (void)tpp_link_conn_step(&g_conn, now, &next);
    while (tpp_link_hub_poll(&g_hub, now) != 0) {
        (void)tpp_link_conn_step(&g_conn, now, &next);
    }
    (void)tpp_link_conn_wait(&g_conn, next < now + 5u ? next : now + 5u);
    *now_ms = tpp_os_now_ms();
    return TPP_UPDATES_OK;
}

int host_link_open(uint32_t port, uint32_t device, thermo_item_hook on_item,
                   tpp_updates_host **host) {
    static tpp_updates_host_io io = {(uint32_t)sizeof io, TPP_UPDATES_ABI_VERSION, NULL,
                                     io_step};
    tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                           .max_packet = UNIT,
                           .mtu = UNIT,
                           .channels = LINK_TABLE_CHANNELS_NEEDED,
                           .max_message = LINK_TABLE_MAX_MESSAGE,
                           .rx_slots = 4u,
                           .tx_slots = 4u,
                           .max_calls = 4u,
                           .stream_window = 2u};
    tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options),
                                .bind_ip = "127.0.0.1", .mtu = UNIT};
    char address[32];
    int32_t rc;
    udp.bind_port = port;
    rc = tpp_updates_host_attach(&g_hub, g_host_mem, (uint32_t)sizeof g_host_mem, host);
    if (rc == TPP_UPDATES_OK) {
        rc = thermo_host_attach(&g_hub, g_thermo_mem, (uint32_t)sizeof g_thermo_mem,
                                &g_thermo);
    }
    if (rc == TPP_UPDATES_OK) {
        rc = tpp_link_hub_fill(&g_hub, &cfg);
    }
    if (rc != TPP_LINK_OK || tpp_link_conn_memory_size(&cfg) > sizeof g_link_mem) {
        return 1;
    }
    (void)snprintf(address, sizeof address, "127.0.0.1:%" PRIu32, device);
    rc =
        tpp_link_udp_connect(&g_conn, address, &udp, &cfg, g_link_mem, sizeof g_link_mem);
    if (rc == TPP_LINK_E_IO) {
        return printf("host: cannot bind the port\n"), 4;
    }
    if (rc != TPP_LINK_OK ||
        tpp_updates_host_use(*host, tpp_link_conn_link(&g_conn), &io) != TPP_UPDATES_OK ||
        thermo_host_use(g_thermo, tpp_link_conn_link(&g_conn), on_item, NULL) !=
            TPP_LINK_OK) {
        return printf("host: set-up failed\n"), 1;
    }
    return 0;
}

int host_link_until(int (*done)(void), uint32_t ms) {
    uint64_t now = tpp_os_now_ms();
    const uint64_t end = now + ms;
    while (!done() && now < end) {
        (void)io_step(NULL, &now);
    }
    return done();
}

int host_link_is_open(void) {
    return tpp_link_get_state(tpp_link_conn_link(&g_conn)) == TPP_LINK_STATE_OPEN;
}

int host_link_configured(void) {
    return thermo_host_seen_get(g_thermo).configure_status != -1;
}

int host_link_replayed(void) {
    return thermo_host_seen_get(g_thermo).replay_status != -1;
}

thermo_host *host_link_thermo(void) {
    return g_thermo;
}

tpp_link *host_link_link(void) {
    return tpp_link_conn_link(&g_conn);
}

void host_link_close(void) {
    tpp_link_conn_close(&g_conn);
}
