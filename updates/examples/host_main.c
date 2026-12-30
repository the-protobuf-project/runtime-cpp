// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/examples/host_main.c The updates host on a computer: the procedure of
   tpp_updates (run.h) over the host calls and a Link over UDP on 127.0.0.1. It says what
   it does in lines that begin with "host: ". Usage: updates_host --port N --device M
   --image FILE --manifest FILE [--attempt N] [--in-trial confirm|revert|wait]
   [--no-apply] [--chunk N] [--timeout-s S] The manifest file is what updates_sign writes:
   the key id (4 bytes), the 108-byte body, the 64-byte signature. Exit code: 0 confirmed;
   20 rolled back; 21 failed; 22 cancelled; 23 stalled; 24 unreachable; 25 refused; 26
   unknown; 27 foreign (another attempt is active); 28 ready (not applied); 29 trial (left
   to the caller); 2 usage; 4 the port is taken; 1 anything else.
   @ingroup updates_examples */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.table.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"
#include "tpp/link_hub.h"
#include "tpp/updates/run.h"

#define UNIT 244u

static _Alignas(8) uint8_t g_link_mem[16384], g_host_mem[16384];
static tpp_link_hub g_hub;
static tpp_link_conn g_conn;
static FILE *g_image;
static uint32_t g_state_seen, g_offset_seen;

/** One step of the host's link and hub at the OS clock, then a wait of at most 5 ms;
 * *now_ms is the time after it. */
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

/** Reads len bytes of the image file at offset; 0, or -1 when the file is shorter. */
static int32_t read_image(void *user, uint32_t offset, uint8_t *buf, uint32_t len) {
    (void)user;
    return fseek(g_image, (long)offset, SEEK_SET) == 0 &&
                   fread(buf, 1, len, g_image) == len
               ? 0
               : -1;
}

/* One line for each change of the state and of the outcome, and for each tenth of the
 * image. */
static void sink(void *user, const tpp_updates_attempt *r) {
    (void)user;
    if (r->outcome == TPP_UPDATES_OUTCOME_NONE && r->state == g_state_seen &&
        r->offset / (r->size / 10u + 1u) == g_offset_seen) {
        return;
    }
    g_state_seen = r->state, g_offset_seen = r->offset / (r->size / 10u + 1u);
    printf("host: record attempt %" PRIu32 " state %" PRIu32 " reason %" PRIu32
           " offset %" PRIu32 " of %" PRIu32 " segments %" PRIu32 " sent %" PRIu32
           " resent %" PRIu32 " calls %" PRIu32 " errors %" PRIu32 " outcome %" PRIu32
           "\n",
           r->attempt_id, r->state, r->reason, r->offset, r->size, r->segments,
           r->bytes_sent, r->resends, r->calls, r->error_count, r->outcome);
}

/** Parses w as a decimal number no greater than max into *out; 1 when it is one, else 0.
 */
static int number(const char *w, uint32_t *out, uint32_t max) {
    char *end = NULL;
    const unsigned long v = strtoul(w, &end, 10);
    if (end == w || *end != '\0' || v > max) {
        return 0;
    }
    return *out = (uint32_t)v, 1;
}

/** Loads a signed offer from path: a 4-byte key id (little-endian), the 108-byte body and
 * the 64-byte signature; 1 when all of it was read. */
static int load(const char *path, uint32_t *key, uint8_t body[108], uint8_t sig[64]) {
    uint8_t k[4] = {0};
    FILE *f = fopen(path, "rb");
    const int ok = f != NULL && fread(k, 1, 4, f) == 4 && fread(body, 1, 108, f) == 108 &&
                   fread(sig, 1, 64, f) == 64;
    if (f != NULL) {
        (void)fclose(f);
    }
    *key = (uint32_t)k[0] | ((uint32_t)k[1] << 8) | ((uint32_t)k[2] << 16) |
           ((uint32_t)k[3] << 24);
    return ok;
}

/** The exit status of the program for an update outcome: 0 for done, 20 and up for each
 * failure, 1 for anything else. */
static int exit_of(uint32_t outcome) {
    static const int kExit[] = {1, 0, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29};
    return outcome < sizeof kExit / sizeof kExit[0] ? kExit[outcome] : 1;
}

/** Runs the host: reads the image and the manifest, connects to the device on a Link over
 * UDP and runs one update attempt; the exit code of its outcome, or 1, 2 or 4 when it
 * cannot start. */
int main(int argc, char **argv) {
    uint32_t port = 0u, device = 0u, attempt = 7u, chunk = 0u, timeout_s = 600u, key = 0u,
             in_trial = TPP_UPDATES_IN_TRIAL_CONFIRM, apply = 1u;
    const char *image = NULL, *manifest = NULL;
    uint8_t body[108], sig[64];
    tpp_updates_host *host = NULL;
    tpp_updates_run run;
    tpp_updates_attempt rec;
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
    tpp_updates_host_io io = {(uint32_t)sizeof io, TPP_UPDATES_ABI_VERSION, NULL,
                              io_step};
    char address[32];
    int32_t rc;
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    for (int i = 1; i < argc; i++) {
        const char *k = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (strcmp(k, "--no-apply") == 0) {
            apply = 0u;
            continue;
        }
        if (v == NULL) {
            return fprintf(stderr,
                           "usage: %s --port N --device M --image FILE --manifest FILE "
                           "[--attempt N] [--in-trial confirm|revert|wait] [--no-apply] "
                           "[--chunk N] "
                           "[--timeout-s S]\n",
                           argv[0]),
                   2;
        }
        if ((strcmp(k, "--port") == 0 && number(v, &port, 65535u)) ||
            (strcmp(k, "--device") == 0 && number(v, &device, 65535u)) ||
            (strcmp(k, "--attempt") == 0 && number(v, &attempt, 1u << 30)) ||
            (strcmp(k, "--chunk") == 0 && number(v, &chunk, 240u)) ||
            (strcmp(k, "--timeout-s") == 0 && number(v, &timeout_s, 86400u))) {
            i++;
        } else if (strcmp(k, "--image") == 0) {
            image = v, i++;
        } else if (strcmp(k, "--manifest") == 0) {
            manifest = v, i++;
        } else if (strcmp(k, "--in-trial") == 0) {
            in_trial = strcmp(v, "revert") == 0 ? TPP_UPDATES_IN_TRIAL_REVERT
                       : strcmp(v, "wait") == 0 ? TPP_UPDATES_IN_TRIAL_WAIT
                                                : TPP_UPDATES_IN_TRIAL_CONFIRM,
            i++;
        } else {
            return fprintf(stderr, "unknown argument %s\n", k), 2;
        }
    }
    if (image != NULL) {
        g_image = fopen(image, "rb");
    }
    if (port == 0u || device == 0u || g_image == NULL || manifest == NULL ||
        !load(manifest, &key, body, sig)) {
        return fprintf(stderr, "usage: see the header\n"), 2;
    }
    (void)fseek(g_image, 0, SEEK_END);
    memset(&run, 0, sizeof run);
    run.struct_size = (uint32_t)sizeof run, run.abi_version = TPP_UPDATES_ABI_VERSION,
    run.attempt_id = attempt, run.body = body, run.signature = sig, run.key_id = key;
    run.preferred_chunk = chunk,
    run.image = (tpp_updates_image){.size = (uint32_t)ftell(g_image), .read = read_image},
    run.apply = apply, run.in_trial = in_trial, run.sink = sink;
    run.total_ms = timeout_s * 1000u, run.connect_ms = timeout_s * 1000u;
    printf("host: updates_host (C, runtime-cpp), UDP 127.0.0.1:%" PRIu32
           " to 127.0.0.1:%" PRIu32 "\n",
           port, device);
    printf("host: image %s, %" PRIu32 " bytes, attempt %" PRIu32 ", key id %" PRIu32
           " (a TEST key id)\n",
           image, run.image.size, attempt, key);
    udp.bind_port = port;
    rc = tpp_updates_host_attach(&g_hub, g_host_mem, (uint32_t)sizeof g_host_mem, &host);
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
        tpp_updates_host_use(host, tpp_link_conn_link(&g_conn), &io) != TPP_UPDATES_OK) {
        return printf("host: set-up failed\n"), 1;
    }
    if (tpp_updates_host_run(host, &run, &rec) != TPP_UPDATES_OK) {
        return printf("host: run refused\n"), 1;
    }
    printf("host: outcome %" PRIu32 " reason %" PRIu32 " segments %" PRIu32
           " sent %" PRIu32 " resent %" PRIu32 " calls %" PRIu32 " errors %" PRIu32 "\n",
           rec.outcome, rec.outcome_reason, rec.segments, rec.bytes_sent, rec.resends,
           rec.calls, rec.error_count);
    tpp_link_conn_close(&g_conn);
    (void)fclose(g_image);
    return exit_of(rec.outcome);
}
