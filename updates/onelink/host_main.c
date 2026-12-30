// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/onelink/host_main.c The updates host with a product's service on ONE link, on a computer: the procedure of tpp_updates (run.h) and the Thermometer of acme.thermo.v1 (thermo_host.h) on a Link over UDP on
   127.0.0.1, against updates_onelink_device. It says what it does in lines that begin with "host: ". Usage: updates_onelink_host --port N --device M --image FILE --manifest FILE
   [--attempt N] [--in-trial confirm|revert|wait] [--no-apply] [--chunk N] [--timeout-s S] [--configure MS] [--replay COUNT]. --configure calls ConfigureReporting first; --replay starts
   ReplayReadings(COUNT) before the update, so that the stream is open while UploadImage runs, and waits for its end after it. Exit code as updates_host: 0 confirmed; 20 rolled back;
   21 failed; 22 cancelled; 23 stalled; 24 unreachable; 25 refused; 26 unknown; 27 foreign; 28 ready; 29 trial; 2 usage; 4 the port is taken; 1 anything else; and 30 when the device
   was made with another table (the names agreed are not all 13), 31 when the Thermometer's calls did not end as they must. @ingroup updates_onelink */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.table.h"
#include "link/drivers/udp/connect.h"
#include "link/platforms/os/os.h"
#include "thermo_host.h"
#include "tpp/link_hub.h"
#include "tpp/updates/run.h"

/** The largest unit of the UDP link, in bytes. */
#define UNIT 244u

/** @{ */ static _Alignas(8) uint8_t g_link_mem[16384], g_host_mem[16384], g_thermo_mem[2048];
/**< the memory of the link, the updates host and the Thermometer */ /** @} */
static thermo_host *g_thermo;                                        /**< the host side of the Thermometer */
static tpp_link_hub g_hub;                                           /**< the hub of the services */
static tpp_link_conn g_conn;                                         /**< the UDP link */
static FILE *g_image;                                                /**< the image file */
/** @{ */ static uint32_t g_state_seen, g_offset_seen; /**< the state and the tenth of the image of the last line printed */ /** @} */

/** One step of the host's link and hub at the OS clock, then a wait of at most 5 ms; *now_ms is the time after it. @param user not used @param now_ms the time after the step @return OK */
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

/** Reads len bytes of the image file at offset; @param user not used @param offset where to read @param buf where the bytes go @param len how many @return 0, or -1 when the file is shorter */
static int32_t read_image(void *user, uint32_t offset, uint8_t *buf, uint32_t len) {
    (void)user;
    return fseek(g_image, (long)offset, SEEK_SET) == 0 && fread(buf, 1, len, g_image) == len ? 0 : -1;
}

/** The sink of the run: one line for each change of the state and of the outcome, and for each tenth of the image. @param user not used @param r the record of the attempt */
static void sink(void *user, const tpp_updates_attempt *r) {
    (void)user;
    if (r->outcome == TPP_UPDATES_OUTCOME_NONE && r->state == g_state_seen && r->offset / (r->size / 10u + 1u) == g_offset_seen) {
        return;
    }
    g_state_seen = r->state, g_offset_seen = r->offset / (r->size / 10u + 1u);
    printf("host: record attempt %" PRIu32 " state %" PRIu32 " reason %" PRIu32 " offset %" PRIu32 " of %" PRIu32 " segments %" PRIu32 " sent %" PRIu32
           " resent %" PRIu32 " calls %" PRIu32 " errors %" PRIu32 " outcome %" PRIu32 "\n",
           r->attempt_id, r->state, r->reason, r->offset, r->size, r->segments, r->bytes_sent, r->resends, r->calls, r->error_count, r->outcome);
}

/** An item of the replay taken by the host: one line. @param user not used @param item the number of the item, from 1 */
static void on_item(void *user, uint32_t item) {
    (void)user;
    printf("host: thermometer: replay item %" PRIu32 " taken\n", item);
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

/** Loads a signed offer from path: a 4-byte key id (little-endian), the 108-byte body and the 64-byte signature; @param path the file @param key the key id @param body the body @param sig the signature @return 1 when all of it was read, else 0 */
static int load(const char *path, uint32_t *key, uint8_t body[108], uint8_t sig[64]) {
    uint8_t k[4] = {0};
    FILE *f = fopen(path, "rb");
    const int ok = f != NULL && fread(k, 1, 4, f) == 4 && fread(body, 1, 108, f) == 108 && fread(sig, 1, 64, f) == 64;
    if (f != NULL) {
        (void)fclose(f);
    }
    *key = (uint32_t)k[0] | ((uint32_t)k[1] << 8) | ((uint32_t)k[2] << 16) | ((uint32_t)k[3] << 24);
    return ok;
}

/** Steps the link until done() holds or ms have passed. @param done the condition @param ms the most time @return what done() gives at the end */
static int until(int (*done)(void), uint32_t ms) {
    uint64_t now = tpp_os_now_ms();
    const uint64_t end = now + ms;
    while (!done() && now < end) {
        (void)io_step(NULL, &now);
    }
    return done();
}

/** True when the host's link has an open session. @return 1 when it is open, else 0 */
static int is_open(void) {
    return tpp_link_get_state(tpp_link_conn_link(&g_conn)) == TPP_LINK_STATE_OPEN;
}
/** True when the device answered the host's ConfigureReporting. @return 1 when it answered, else 0 */
static int configured(void) {
    return thermo_host_seen_get(g_thermo).configure_status != -1;
}
/** True when the device answered the host's ReplayReadings. @return 1 when it answered, else 0 */
static int replayed(void) {
    return thermo_host_seen_get(g_thermo).replay_status != -1;
}

/** The exit status of the program for an update outcome: 0 for done, 20 and up for each failure, 1 for anything else. @param outcome a tpp_updates_outcome @return the exit status */
static int exit_of(uint32_t outcome) {
    static const int kExit[] = {1, 0, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29};
    return outcome < sizeof kExit / sizeof kExit[0] ? kExit[outcome] : 1;
}

/** The host program: reads the command line, the image and the signed offer, opens the link and runs the update, with the Thermometer's calls when asked. @param argc the count of the words @param argv the words @return the exit status of the outcome (exit_of), 2 for a bad command line, 4 for a port that is taken, 30 for another table, 31 for a failed replay, else 1 */
int main(int argc, char **argv) {
    uint32_t port = 0u, device = 0u, attempt = 7u, chunk = 0u, timeout_s = 600u, key = 0u, in_trial = TPP_UPDATES_IN_TRIAL_CONFIRM, apply = 1u, configure = 0u,
             replay = 0u;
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
    tpp_link_udp_options udp = {TPP_LINK_HEAD(tpp_link_udp_options), .bind_ip = "127.0.0.1", .mtu = UNIT};
    tpp_updates_host_io io = {(uint32_t)sizeof io, TPP_UPDATES_ABI_VERSION, NULL, io_step};
    char address[32];
    tpp_link_peer_info peer = {TPP_LINK_HEAD(tpp_link_peer_info)};
    thermo_seen seen;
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
                           "usage: %s --port N --device M --image FILE --manifest FILE [--attempt N] [--in-trial confirm|revert|wait] [--no-apply] [--chunk N] "
                           "[--timeout-s S] [--configure MS] [--replay COUNT]\n",
                           argv[0]),
                   2;
        }
        if ((strcmp(k, "--port") == 0 && number(v, &port, 65535u)) || (strcmp(k, "--device") == 0 && number(v, &device, 65535u)) ||
            (strcmp(k, "--attempt") == 0 && number(v, &attempt, 1u << 30)) || (strcmp(k, "--chunk") == 0 && number(v, &chunk, 240u)) ||
            (strcmp(k, "--timeout-s") == 0 && number(v, &timeout_s, 86400u)) || (strcmp(k, "--configure") == 0 && number(v, &configure, 60000u)) ||
            (strcmp(k, "--replay") == 0 && number(v, &replay, 60u))) {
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
    if (port == 0u || device == 0u || g_image == NULL || manifest == NULL || !load(manifest, &key, body, sig)) {
        return fprintf(stderr, "usage: see the header\n"), 2;
    }
    (void)fseek(g_image, 0, SEEK_END);
    memset(&run, 0, sizeof run);
    run.struct_size = (uint32_t)sizeof run, run.abi_version = TPP_UPDATES_ABI_VERSION, run.attempt_id = attempt, run.body = body, run.signature = sig,
    run.key_id = key;
    run.preferred_chunk = chunk, run.image = (tpp_updates_image){.size = (uint32_t)ftell(g_image), .read = read_image}, run.apply = apply,
    run.in_trial = in_trial, run.sink = sink;
    run.total_ms = timeout_s * 1000u, run.connect_ms = timeout_s * 1000u;
    printf("host: updates_onelink_host (C, runtime-cpp), UDP 127.0.0.1:%" PRIu32 " to 127.0.0.1:%" PRIu32 "\n", port, device);
    printf("host: image %s, %" PRIu32 " bytes, attempt %" PRIu32 ", key id %" PRIu32 " (a TEST key id)\n", image, run.image.size, attempt, key);
    udp.bind_port = port;
    rc = tpp_updates_host_attach(&g_hub, g_host_mem, (uint32_t)sizeof g_host_mem, &host);
    if (rc == TPP_UPDATES_OK) {
        rc = thermo_host_attach(&g_hub, g_thermo_mem, (uint32_t)sizeof g_thermo_mem, &g_thermo);
    }
    if (rc == TPP_UPDATES_OK) {
        rc = tpp_link_hub_fill(&g_hub, &cfg);
    }
    if (rc != TPP_LINK_OK || tpp_link_conn_memory_size(&cfg) > sizeof g_link_mem) {
        return 1;
    }
    (void)snprintf(address, sizeof address, "127.0.0.1:%" PRIu32, device);
    rc = tpp_link_udp_connect(&g_conn, address, &udp, &cfg, g_link_mem, sizeof g_link_mem);
    if (rc == TPP_LINK_E_IO) {
        return printf("host: cannot bind the port\n"), 4;
    }
    if (rc != TPP_LINK_OK || tpp_updates_host_use(host, tpp_link_conn_link(&g_conn), &io) != TPP_UPDATES_OK ||
        thermo_host_use(g_thermo, tpp_link_conn_link(&g_conn), on_item, NULL) != TPP_LINK_OK) {
        return printf("host: set-up failed\n"), 1;
    }
    if (!until(is_open, timeout_s * 1000u)) {
        return printf("host: no session with the device\n"), exit_of(TPP_UPDATES_OUTCOME_UNREACHABLE);
    }
    (void)tpp_link_get_peer_info(tpp_link_conn_link(&g_conn), &peer);
    printf("host: link open: names agreed %" PRIu32 " of %u, schemas equal %s\n", peer.agreed_names, LINK_TABLE_N, peer.schemas_equal != 0u ? "true" : "false");
    if (peer.agreed_names != LINK_TABLE_N) {
        return printf("host: the device was made with another table than this host\n"), 30;
    }
    if (configure != 0u && thermo_host_configure(g_thermo, configure, tpp_os_now_ms()) == TPP_LINK_OK && until(configured, 5000u)) {
        printf("host: thermometer: ConfigureReporting(%" PRIu32 " ms) status %d, interval %" PRIu32 " ms\n", configure,
               (int)thermo_host_seen_get(g_thermo).configure_status, thermo_host_seen_get(g_thermo).interval_ms);
    }
    if (replay != 0u && thermo_host_replay(g_thermo, (int32_t)replay, tpp_os_now_ms()) != TPP_LINK_OK) {
        return printf("host: thermometer: the replay was refused\n"), 31;
    }
    if (tpp_updates_host_run(host, &run, &rec) != TPP_UPDATES_OK) {
        return printf("host: run refused\n"), 1;
    }
    printf("host: outcome %" PRIu32 " reason %" PRIu32 " segments %" PRIu32 " sent %" PRIu32 " resent %" PRIu32 " calls %" PRIu32 " errors %" PRIu32 "\n",
           rec.outcome, rec.outcome_reason, rec.segments, rec.bytes_sent, rec.resends, rec.calls, rec.error_count);
    seen = thermo_host_seen_get(g_thermo);
    if (replay != 0u && until(replayed, 10000u)) {
        seen = thermo_host_seen_get(g_thermo);
    }
    if (replay != 0u) {
        printf("host: thermometer: replay of %" PRIu32 " ended with status %d, %" PRIu32 " items, in order %" PRIu32 "\n", replay, (int)seen.replay_status,
               seen.items, seen.ordered);
    }
    tpp_link_conn_close(&g_conn);
    (void)fclose(g_image);
    if (rec.outcome == TPP_UPDATES_OUTCOME_CONFIRMED && replay != 0u && (seen.replay_status != 0 || seen.items != replay || seen.ordered == 0u)) {
        return 31;
    }
    return exit_of(rec.outcome);
}
