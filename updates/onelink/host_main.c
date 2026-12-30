// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/host_main.c The updates host with a product's service on ONE
   link, on a computer: the procedure of tpp_updates (run.h) and the Thermometer of
   acme.thermo.v1 (thermo_host.h) on a Link over UDP on 127.0.0.1, against
   updates_onelink_device. It says what it does in lines that begin with "host: ". Usage:
   updates_onelink_host --port N --device M --image FILE --manifest FILE
   [--attempt N] [--in-trial confirm|revert|wait] [--no-apply] [--chunk N] [--timeout-s S]
   [--configure MS] [--replay COUNT]. --configure calls ConfigureReporting first; --replay
   starts ReplayReadings(COUNT) before the update, so that the stream is open while
   UploadImage runs, and waits for its end after it. Exit code as updates_host: 0
   confirmed; 20 rolled back; 21 failed; 22 cancelled; 23 stalled; 24 unreachable; 25
   refused; 26 unknown; 27 foreign; 28 ready; 29 trial; 2 usage; 4 the port is taken; 1
   anything else; and 30 when the device was made with another table (the names agreed are
   not all 13), 31 when the Thermometer's calls did not end as they must. The command line
   is read by host_args.c; the link is set up and stepped by host_link.c.
   @ingroup updates_onelink */
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "host_args.h"
#include "host_link.h"
#include "link.table.h"
#include "link/platforms/os/os.h"
#include "thermo_host.h"
#include "tpp/updates/run.h"

/// the image file
static FILE *g_image;
/** @{ */ static uint32_t g_state_seen, g_offset_seen;
/**< the state and the tenth of the image of the last line printed */ /** @} */

/** Reads len bytes of the image file at offset; @param user not used @param offset where
 * to read @param buf where the bytes go @param len how many @return 0, or -1 when the
 * file is shorter */
static int32_t read_image(void *user, uint32_t offset, uint8_t *buf, uint32_t len) {
    (void)user;
    return fseek(g_image, (long)offset, SEEK_SET) == 0 &&
                   fread(buf, 1, len, g_image) == len
               ? 0
               : -1;
}

/** The sink of the run: one line for each change of the state and of the outcome, and for
 * each tenth of the image. @param user not used @param r the record of the attempt */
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

/** An item of the replay taken by the host: one line. @param user not used @param item
 * the number of the item, from 1 */
static void on_item(void *user, uint32_t item) {
    (void)user;
    printf("host: thermometer: replay item %" PRIu32 " taken\n", item);
}

/** The exit status of the program for an update outcome: 0 for done, 20 and up for each
 * failure, 1 for anything else. @param outcome a tpp_updates_outcome @return the exit
 * status */
static int exit_of(uint32_t outcome) {
    static const int kExit[] = {1, 0, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29};
    return outcome < sizeof kExit / sizeof kExit[0] ? kExit[outcome] : 1;
}

/** The host program: reads the command line, the image and the signed offer, opens the
 * link and runs the update, with the Thermometer's calls when asked. @param argc the
 * count of the words @param argv the words @return the exit status of the outcome
 * (exit_of), 2 for a bad command line, 4 for a port that is taken, 30 for another table,
 * 31 for a failed replay, else 1 */
int main(int argc, char **argv) {
    host_args a;
    uint32_t key = 0u;
    uint8_t body[108], sig[64];
    tpp_updates_host *host = NULL;
    tpp_updates_run run;
    tpp_updates_attempt rec;
    tpp_link_peer_info peer = {TPP_LINK_HEAD(tpp_link_peer_info)};
    thermo_seen seen;
    int32_t rc;
    (void)setvbuf(stdout, NULL, _IOLBF, 0);
    rc = host_args_parse(argc, argv, &a);
    if (rc != 0) {
        return rc;
    }
    if (a.image != NULL) {
        g_image = fopen(a.image, "rb");
    }
    if (a.port == 0u || a.device == 0u || g_image == NULL || a.manifest == NULL ||
        !host_offer_load(a.manifest, &key, body, sig)) {
        return fprintf(stderr, "usage: see the header\n"), 2;
    }
    (void)fseek(g_image, 0, SEEK_END);
    memset(&run, 0, sizeof run);
    run.struct_size = (uint32_t)sizeof run, run.abi_version = TPP_UPDATES_ABI_VERSION,
    run.attempt_id = a.attempt, run.body = body, run.signature = sig, run.key_id = key;
    run.preferred_chunk = a.chunk,
    run.image = (tpp_updates_image){.size = (uint32_t)ftell(g_image), .read = read_image},
    run.apply = a.apply, run.in_trial = a.in_trial, run.sink = sink;
    run.total_ms = a.timeout_s * 1000u, run.connect_ms = a.timeout_s * 1000u;
    printf("host: updates_onelink_host (C, runtime-cpp), UDP 127.0.0.1:%" PRIu32
           " to 127.0.0.1:%" PRIu32 "\n",
           a.port, a.device);
    printf("host: image %s, %" PRIu32 " bytes, attempt %" PRIu32 ", key id %" PRIu32
           " (a TEST key id)\n",
           a.image, run.image.size, a.attempt, key);
    rc = host_link_open(a.port, a.device, on_item, &host);
    if (rc != 0) {
        return rc;
    }
    if (!host_link_until(host_link_is_open, a.timeout_s * 1000u)) {
        return printf("host: no session with the device\n"),
               exit_of(TPP_UPDATES_OUTCOME_UNREACHABLE);
    }
    (void)tpp_link_get_peer_info(host_link_link(), &peer);
    printf("host: link open: names agreed %" PRIu32 " of %u, schemas equal %s\n",
           peer.agreed_names, LINK_TABLE_N, peer.schemas_equal != 0u ? "true" : "false");
    if (peer.agreed_names != LINK_TABLE_N) {
        return printf("host: the device was made with another table than this host\n"),
               30;
    }
    if (a.configure != 0u &&
        thermo_host_configure(host_link_thermo(), a.configure, tpp_os_now_ms()) ==
            TPP_LINK_OK &&
        host_link_until(host_link_configured, 5000u)) {
        printf("host: thermometer: ConfigureReporting(%" PRIu32
               " ms) status %d, interval %" PRIu32 " ms\n",
               a.configure,
               (int)thermo_host_seen_get(host_link_thermo()).configure_status,
               thermo_host_seen_get(host_link_thermo()).interval_ms);
    }
    if (a.replay != 0u && thermo_host_replay(host_link_thermo(), (int32_t)a.replay,
                                             tpp_os_now_ms()) != TPP_LINK_OK) {
        return printf("host: thermometer: the replay was refused\n"), 31;
    }
    if (tpp_updates_host_run(host, &run, &rec) != TPP_UPDATES_OK) {
        return printf("host: run refused\n"), 1;
    }
    printf("host: outcome %" PRIu32 " reason %" PRIu32 " segments %" PRIu32
           " sent %" PRIu32 " resent %" PRIu32 " calls %" PRIu32 " errors %" PRIu32 "\n",
           rec.outcome, rec.outcome_reason, rec.segments, rec.bytes_sent, rec.resends,
           rec.calls, rec.error_count);
    seen = thermo_host_seen_get(host_link_thermo());
    if (a.replay != 0u && host_link_until(host_link_replayed, 10000u)) {
        seen = thermo_host_seen_get(host_link_thermo());
    }
    if (a.replay != 0u) {
        printf("host: thermometer: replay of %" PRIu32 " ended with status %d, %" PRIu32
               " items, in order %" PRIu32 "\n",
               a.replay, (int)seen.replay_status, seen.items, seen.ordered);
    }
    host_link_close();
    (void)fclose(g_image);
    if (rec.outcome == TPP_UPDATES_OUTCOME_CONFIRMED && a.replay != 0u &&
        (seen.replay_status != 0 || seen.items != a.replay || seen.ordered == 0u)) {
        return 31;
    }
    return exit_of(rec.outcome);
}