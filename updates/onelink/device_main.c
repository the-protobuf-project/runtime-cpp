// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/onelink/device_main.c The updates device with a product's service on ONE link, on a computer: the Thermometer of acme.thermo.v1 (thermo.h) and the updates service (the core of tpp_updates over the fake platform,
   plat.h) on a Link over UDP on 127.0.0.1, both generated in one run (13 names, Updates on ids 35 to 44, channels 4 to 6). It says what it does in lines that begin with "device: "
   (README.md of this folder). Usage: updates_onelink_device --port N --peer M --image-slot-size BYTES --state FILE [--profile esp|mcuboot] [--health ok|failed] [--healthy-ms N]
   [--trial-timeout-ms N] [--replay-gate none|update] [--seconds S]. With --replay-gate update a ReplayReadings call is held until an update downloads and is let go as the image is
   written, so the stream is open while UploadImage runs (thermo_gate_update); none (the default) sends at once. Exit codes as updates_device: 0 stopped, 75 restart asked (state
   saved), 2 usage, 4 the port is taken, 1 anything else. @ingroup updates_onelink */
#include <inttypes.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.table.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"
#include "updates/examples/plat.h"
#include "tpp/link_hub.h"
#include "tpp/updates/core.h"
#include "thermo.h"
#include "tpp/updates/service.h"

/** The largest unit of the UDP link, in bytes. */
#define UNIT 244u

/** @{ */ static _Alignas(8) uint8_t g_link_mem[16384], g_core_mem[16384], g_svc_mem[4096], g_thermo_mem[2048];
/**< the memory of the link, the core, the updates glue and the Thermometer */ /** @} */
static thermo *g_thermo;                                                       /**< the Thermometer */
static thermo_update_gate g_gate;                                              /**< the gate that ties a replay to the update */
static plat g_plat;                                                            /**< the fake platform, kept in the state file */
static tpp_link_hub g_hub;                                                     /**< the hub of the services */
static tpp_link_conn g_conn;                                                   /**< the UDP link */
static volatile sig_atomic_t g_stop;                                           /**< a signal asked the main loop to end */

/** SIGINT and SIGTERM: asks the main loop to end. @param sig the signal */
static void on_signal(int sig) {
    (void)sig;
    g_stop = 1;
}

/** The record hook of the core: prints each record the device writes. @param user not used @param attempt the attempt @param state its state @param offset its offset @param size its size */
static void note(void *user, uint32_t attempt, uint32_t state, uint32_t offset, uint32_t size) {
    (void)user;
    printf("device: record attempt %" PRIu32 " state %" PRIu32 " offset %" PRIu32 " of %" PRIu32 "\n", attempt, state, offset, size);
}

/** Parses w as a decimal number no greater than max into *out. @param w the word @param out the number @param max the largest allowed @return 1 when it is one, else 0 */
static int number(const char *w, uint32_t *out, uint32_t max) {
    char *end = NULL;
    const unsigned long v = strtoul(w, &end, 10);
    if (end == w || *end != '\0' || v > max) {
        return 0;
    }
    return *out = (uint32_t)v, 1;
}

/** The options of the command line. */
typedef struct args {
    /** @{ */ uint32_t port, peer, slot, seconds, healthy_ms, trial_ms, profile, health, gate;
    /**< --port, --peer, --image-slot-size, --seconds, --healthy-ms, --trial-timeout-ms, --profile, --health failed, --replay-gate update */ /** @} */
    const char *state; /**< --state, the state file */
} args;

/** Reads the command line into a; the options that are required must be there. @param argc the count of the words @param argv the words @param a the options @return 1 when they are valid, 0 when an option is unknown, its value is not valid or a required one is missing */
static int parse(int argc, char **argv, args *a) {
    a->healthy_ms = 600000u, a->trial_ms = 1800000u, a->profile = FAKE_BOOT_ESP;
    for (int i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i], *v = argv[i + 1];
        if (strcmp(k, "--port") == 0               ? !number(v, &a->port, 65535u)
            : strcmp(k, "--peer") == 0             ? !number(v, &a->peer, 65535u)
            : strcmp(k, "--image-slot-size") == 0  ? !number(v, &a->slot, 1u << 22)
            : strcmp(k, "--seconds") == 0          ? !number(v, &a->seconds, 86400u)
            : strcmp(k, "--healthy-ms") == 0       ? !number(v, &a->healthy_ms, 1u << 30)
            : strcmp(k, "--trial-timeout-ms") == 0 ? !number(v, &a->trial_ms, 1u << 30)
                                                   : 0) {
            return 0;
        }
        if (strcmp(k, "--state") == 0) {
            a->state = v;
        } else if (strcmp(k, "--profile") == 0) {
            a->profile = strcmp(v, "mcuboot") == 0 ? FAKE_BOOT_MCUBOOT : FAKE_BOOT_ESP;
        } else if (strcmp(k, "--health") == 0) {
            a->health = strcmp(v, "failed") == 0;
        } else if (strcmp(k, "--replay-gate") == 0) {
            a->gate = strcmp(v, "update") == 0;
        }
    }
    return argc % 2 == 1 && a->port != 0u && a->peer != 0u && a->slot >= 4096u && a->state != NULL;
}

/** Makes the updates core over the fake platform with the options of the command line; null when it cannot be made. @param a the options @return the core, or null */
static tpp_updates *start_core(const args *a) {
    tpp_updates_config c;
    tpp_updates *u = NULL;
    memset(&c, 0, sizeof c);
    c.struct_size = (uint32_t)sizeof c, c.abi_version = TPP_UPDATES_ABI_VERSION;
    c.boot = &g_plat.d.boot.ops, c.slot = &g_plat.d.slot.ops, c.store = &g_plat.d.store.ops, c.crypto = &g_plat.d.crypto, c.clock = &g_plat.d.clock,
    c.hooks = &g_plat.d.hooks;
    memset(c.product_id, 0x50, 16);
    c.staging_count = 2u, c.max_chunk = 192u;
    c.confirm.mode = TPP_UPDATES_CONFIRM_HOST_OR_SELF, c.confirm.healthy_ms = a->healthy_ms, c.confirm.trial_timeout_ms = a->trial_ms;
    g_plat.d.h.health = a->health ? TPP_UPDATES_HEALTH_FAILED : TPP_UPDATES_HEALTH_OK;
    if ((uint32_t)tpp_updates_memory_size(&c) > sizeof g_core_mem || tpp_updates_init(g_core_mem, (uint32_t)sizeof g_core_mem, &c, &u) != 0 ||
        tpp_updates_start(u) != 0) {
        return NULL;
    }
    return u;
}

/** The link: the hub with the service, the config, UDP, then the service on the link. @param a the options @param u the core @param svc the updates glue @return 0, 4 for a port that is taken, else 1 */
static int open_link(const args *a, tpp_updates *u, tpp_updates_service **svc) {
    tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                           .max_packet = UNIT,
                           .mtu = UNIT,
                           .channels = LINK_TABLE_CHANNELS_NEEDED,
                           .max_message = LINK_TABLE_MAX_MESSAGE,
                           .rx_slots = 4u,
                           .tx_slots = 4u,
                           .max_calls = 4u,
                           .stream_window = 2u};
    tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options), .bind_ip = "127.0.0.1", .bind_port = a->port, .mtu = UNIT};
    char address[32];
    int32_t rc = tpp_updates_attach(&g_hub, g_svc_mem, (uint32_t)sizeof g_svc_mem, u, 2u, svc);
    g_gate.core = u;
    if (rc == TPP_UPDATES_OK) {
        rc = thermo_attach(&g_hub, g_thermo_mem, (uint32_t)sizeof g_thermo_mem, a->gate ? thermo_gate_update : NULL, &g_gate, &g_thermo);
    }
    if (rc == TPP_UPDATES_OK) {
        rc = tpp_link_hub_fill(&g_hub, &cfg);
    }
    if (rc != TPP_LINK_OK || tpp_link_conn_memory_size(&cfg) > sizeof g_link_mem) {
        return 1;
    }
    (void)snprintf(address, sizeof address, "127.0.0.1:%" PRIu32, a->peer);
    rc = tpp_link_udp_connect(&g_conn, address, &udp, &cfg, g_link_mem, sizeof g_link_mem);
    if (rc == TPP_LINK_E_IO) {
        return 4;
    }
    return rc == TPP_LINK_OK && tpp_updates_use(*svc, tpp_link_conn_link(&g_conn)) == TPP_UPDATES_OK &&
                   thermo_use(g_thermo, tpp_link_conn_link(&g_conn)) == TPP_LINK_OK
               ? 0
               : 1;
}

/** The device program: the fake platform and the core, the link, then the loop until a signal, the time of --seconds or a restart. @param argc the count of the words @param argv the words @return 0, PLAT_EXIT_RESTART for a restart, 2 for a bad command line, 4 for a port that is taken, else 1 */
int main(int argc, char **argv) {
    args a;
    tpp_updates *u;
    tpp_updates_service *svc = NULL;
    tpp_updates_status st;
    uint64_t start, now, until, next = 0u, wake = 0u;
    uint32_t replays = 0u, items = 0u, told = 0u, told_items = 0u;
    int rc;
    memset(&a, 0, sizeof a);
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    if (!parse(argc, argv, &a)) {
        (void)fprintf(stderr,
                      "usage: %s --port N --peer M --image-slot-size BYTES --state FILE [--profile esp|mcuboot] [--health ok|failed] [--healthy-ms N] "
                      "[--trial-timeout-ms N] [--replay-gate none|update] [--seconds S]\n",
                      argv[0]);
        return 2;
    }
    printf("device: updates_onelink_device (C, runtime-cpp), UDP 127.0.0.1:%" PRIu32 " to 127.0.0.1:%" PRIu32 "\n", a.port, a.peer);
    printf("device: table: %u names, names digest 0x%08x, schema digest 0x%08x, %u channels, Thermometer and Updates on one link\n", LINK_TABLE_N,
           LINK_TABLE_NAMES_DIGEST, LINK_TABLE_SCHEMA_DIGEST, LINK_TABLE_CHANNELS_NEEDED);
    printf("device: platform: FAKE (no real flash, no real bootloader), slot %" PRIu32 " bytes, state file %s\n", a.slot, a.state);
    u = plat_open(&g_plat, a.state, a.slot, a.profile) == 0 ? start_core(&a) : NULL;
    if (u == NULL) {
        return printf("device: set-up failed\n"), 1;
    }
    g_plat.note = note;
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    (void)tpp_updates_status_get(u, &st);
    printf("device: running %u.%u.%u.%" PRIu32 " %s, state %" PRIu32 " attempt %" PRIu32 "\n", st.running.major, st.running.minor, st.running.revision,
           st.running.build, st.running_confirmed ? "confirmed" : "in trial", st.state, st.attempt_id);
    rc = open_link(&a, u, &svc);
    if (rc != 0) {
        return printf("device: %s\n", rc == 4 ? "cannot bind the port" : "set-up failed"), rc;
    }
    (void)signal(SIGINT, on_signal), (void)signal(SIGTERM, on_signal);
    printf("device: listening\n");
    start = tpp_os_now_ms();
    while (!g_stop && !g_plat.d.cut.dead && (a.seconds == 0u || tpp_os_now_ms() - start < (uint64_t)a.seconds * 1000u)) {
        now = tpp_os_now_ms(), g_plat.d.now_ms = now - start;
        (void)tpp_link_conn_step(&g_conn, now, &next);
        while (tpp_link_hub_poll(&g_hub, now) != 0) {
            (void)tpp_link_conn_step(&g_conn, now, &next);
        }
        (void)tpp_updates_service_turn(svc, g_plat.d.now_ms, &wake);
        thermo_turn(g_thermo, now);
        (void)tpp_link_conn_step(&g_conn, now, &next);
        thermo_counts(g_thermo, &replays, &items);
        if (items != told_items) {
            told_items = items;
            (void)tpp_updates_status_get(u, &st);
            printf("device: thermometer: %" PRIu32 " items sent, the update is %s at offset %" PRIu32 " of %" PRIu32 "\n", items,
                   st.state == TPP_UPDATES_STATE_DOWNLOADING ? "downloading" : "not downloading", st.offset, st.size);
        }
        if (replays != told) {
            told = replays, printf("device: thermometer: replay ended with OK, %" PRIu32 " items sent in all\n", items);
        }
        until = next;
        if (a.gate && until > now + 20u) {
            until = now + 20u; /* a held replay is looked at again soon */
        }
        if (wake != UINT64_MAX && wake + start < until) {
            until = wake + start; /* the core's time is the time since the start of the program */
        }
        if (wake == 0u) {
            until = now; /* the core has more to do now */
        }
        (void)tpp_link_conn_wait(&g_conn, until);
    }
    rc = g_plat.d.cut.dead ? PLAT_EXIT_RESTART : 0;
    (void)plat_save(&g_plat);
    tpp_link_conn_close(&g_conn);
    printf(rc == 0 ? "device: stopped\n" : "device: restart requested, state saved\n");
    plat_close(&g_plat);
    return rc;
}
