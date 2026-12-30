// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/host_test.c The host against the device over the rig (tests.md
   section 4): a whole update, a lost reply and a lost request at each call, the session
   cut after each unit (also inside a chunk), a device that restarts into the trial, and a
   rollback while nobody was connected. After each run the host and the device must agree.
   @ingroup updates_host */
#include <stdio.h>
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/rig/rig.h"
#include "tpp/updates/run.h"

static rig R;
static uint32_t runs, disagree, sinks, with_errors, with_segments, with_resends,
    dropped_runs, cut_runs, status_seen[32];

/** Reads the new image of the rig, for the updater. */
static int32_t read_image(void *user, uint32_t offset, uint8_t *buf, uint32_t len) {
    memcpy(buf, ((const rig *)user)->s.new_img + offset, len);
    return 0;
}

/* The invariants of the device at each change of the record, and the rule of tests.md
 * section 4: what the device reports is never beyond what it holds. */
static void sink(void *user, const tpp_updates_attempt *rec) {
    tpp_updates_status st = scen_status(&R.s);
    (void)user, sinks++;
    if (rec->attempt_id == st.attempt_id && st.state == TPP_UPDATES_STATE_DOWNLOADING) {
        CHECK(rec->offset <= st.offset);
    }
}

/* The run of the tests: apply, confirm in the trial. */
static tpp_updates_attempt go(uint32_t in_trial, uint32_t apply) {
    tpp_updates_run c;
    tpp_updates_attempt rec;
    memset(&c, 0, sizeof c);
    c.struct_size = (uint32_t)sizeof c, c.abi_version = TPP_UPDATES_ABI_VERSION,
    c.attempt_id = R.s.attempt, c.body = R.s.body, c.signature = R.s.sig,
    c.key_id = FAKE_KEY_ID;
    c.image.size = R.s.new_size, c.image.user = &R, c.image.read = read_image,
    c.apply = apply, c.in_trial = in_trial, c.total_ms = 600000u, c.segment_ms = 60000u,
    c.sink = sink;
    CHECK(rig_wait_open(&R, 5000u));
    CHECK(tpp_updates_host_run(R.hs, &c, &rec) == 0);
    runs++;
    return rec;
}

/* The host's outcome and the device's state say the same thing, and the image that runs
 * is the one that they say. */
static void agree(const tpp_updates_attempt *rec, const char *what) {
    tpp_updates_status st = scen_status(&R.s);
    int ok = 0;
    if (rec->outcome == TPP_UPDATES_OUTCOME_CONFIRMED) {
        ok = st.state == TPP_UPDATES_STATE_CONFIRMED && scen_running_new(&R.s);
    }
    if (rec->outcome == TPP_UPDATES_OUTCOME_ROLLED_BACK) {
        ok = st.state == TPP_UPDATES_STATE_ROLLED_BACK && !scen_running_new(&R.s);
    }
    if (rec->outcome == TPP_UPDATES_OUTCOME_TRIAL) {
        ok = st.state == TPP_UPDATES_STATE_TRIAL && scen_running_new(&R.s);
    }
    if (rec->outcome == TPP_UPDATES_OUTCOME_READY) {
        ok = st.state == TPP_UPDATES_STATE_READY;
    }
    if (!ok) {
        disagree++,
            (void)printf(
                "DISAGREE %s: outcome %u, device state %u reason %u, running new %d\n",
                what, rec->outcome, st.state, st.reason, scen_running_new(&R.s));
    }
    scen_invariants(&R.s, what);
}

/** Opens the rig with an image of size bytes and units of unit bytes; 1 when it opened.
 */
static int open_rig(uint32_t size, uint32_t unit) {
    return rig_open(&R, 1u, 4096u, size, 2u, unit) == 0;
}

/** A clean update from start to confirm; gives back the calls of the host and the units
 * each end sent, and returns the outcome. */
static uint32_t clean(uint32_t size, uint32_t unit, uint32_t *calls, uint32_t *dev_sent,
                      uint32_t *host_sent) {
    tpp_updates_attempt rec;
    CHECK(open_rig(size, unit));
    rec = go(TPP_UPDATES_IN_TRIAL_CONFIRM, 1u);
    agree(&rec, "clean");
    CHECK(rec.outcome == TPP_UPDATES_OUTCOME_CONFIRMED && rec.segments >= 1u &&
          rec.bytes_sent == size && rec.resends == 0u && rec.offered_ms != 0u &&
          rec.trial_ms != 0u && rec.ended_ms != 0u);
    *calls = tpp_updates_host_notes_get(R.hs).calls, *dev_sent = (uint32_t)R.dev.sent,
    *host_sent = (uint32_t)R.host.sent;
    rig_close(&R);
    return rec.outcome;
}

/* One run with a fault, compared with the clean run. */
static void faulted(uint32_t size, uint32_t unit, uint32_t call, uint32_t end,
                    uint32_t ms, uint32_t cut_after) {
    tpp_updates_attempt rec;
    char what[64];
    (void)snprintf(what, sizeof what, "call %u end %u ms %u cut %u", call, end, ms,
                   cut_after);
    CHECK(open_rig(size, unit));
    R.fault_call = call, R.fault_end = end, R.fault_ms = ms, R.cut_after = cut_after,
    R.cut_end = end;
    rec = go(TPP_UPDATES_IN_TRIAL_CONFIRM, 1u);
    agree(&rec, what);
    CHECK(rec.outcome == TPP_UPDATES_OUTCOME_CONFIRMED);
    with_errors += rec.error_count != 0u, with_segments += rec.segments > 1u,
        with_resends += rec.resends != 0u,
        dropped_runs += R.dev.dropped + R.host.dropped != 0u;
    cut_runs += cut_after != 0u && R.cut_after == 0u;
    for (uint32_t i = 0u; i < rec.error_count && i < TPP_UPDATES_RECORD_ERRORS; i++) {
        status_seen[(uint32_t)rec.errors[i].status & 31u]++;
    }
    rig_close(&R);
}

/** A device reset in its trial while the host was away reports ROLLED_BACK when the host
 * comes back. */
static void rolled_back_alone(void) {
    tpp_updates_attempt rec = {0};
    CHECK(open_rig(3072u, RIG_UNIT));
    rec = go(TPP_UPDATES_IN_TRIAL_WAIT, 1u);
    agree(&rec, "trial");
    CHECK(rec.outcome == TPP_UPDATES_OUTCOME_TRIAL);
    CHECK(rig_device_restart(&R, TPP_UPDATES_RESET_WATCHDOG) ==
          0); /* a reset in the trial, nobody is asking */
    rec = go(TPP_UPDATES_IN_TRIAL_CONFIRM,
             1u); /* the host returns: the device says ROLLED_BACK */
    agree(&rec, "rolled back while alone");
    CHECK(rec.outcome == TPP_UPDATES_OUTCOME_ROLLED_BACK &&
          rec.outcome_reason == TPP_UPDATES_REASON_TRIAL_RESET);
    rig_close(&R);
    CHECK(open_rig(3072u, RIG_UNIT));
    rec = go(TPP_UPDATES_IN_TRIAL_REVERT, 1u);
    agree(&rec, "revert");
    CHECK(rec.outcome == TPP_UPDATES_OUTCOME_ROLLED_BACK);
    rig_close(&R);
}

/** Runs a clean update, then the same with a lost request or reply at each call; 0 when
 * every check passes. */
int main(void) {
    uint32_t calls = 0u, ds = 0u, hs = 0u;
    (void)clean(3072u, RIG_UNIT, &calls, &ds, &hs);
    (void)printf("clean run: %u calls, %u units from the device, %u from the host\n",
                 calls, ds, hs);
    for (uint32_t k = 1u; k <= calls;
         k++) { /* a lost reply and a lost request at each call, short (Link repairs it)
                   and long (the host sees the failure) */
        faulted(3072u, RIG_UNIT, k, 0u, 600u, 0u);
        faulted(3072u, RIG_UNIT, k, 0u, 7000u, 0u);
        faulted(3072u, RIG_UNIT, k, 1u, 600u, 0u);
        faulted(3072u, RIG_UNIT, k, 1u, 7000u, 0u);
    }
    for (uint32_t k = 1u; k <= ds; k += 3u) {
        faulted(3072u, 128u, 0u, 0u, 0u,
                k); /* the session cut after the k-th unit of the device, units of 128
                       bytes: also inside a chunk */
    }
    for (uint32_t k = 1u; k <= hs; k += 3u) {
        faulted(3072u, 128u, 0u, 1u, 0u, k);
    }
    rolled_back_alone();
    (void)printf(
        "faults seen by the host: %u runs with a link error, %u with a second "
        "UploadImage call, %u with bytes sent again; %u runs dropped units, %u cut the "
        "session; statuses:",
        with_errors, with_segments, with_resends, dropped_runs, cut_runs);
    for (uint32_t i = 0u; i < 32u; i++) {
        if (status_seen[i] != 0u) {
            (void)printf(" %u x %u", i, status_seen[i]);
        }
    }
    (void)printf("\n");
    (void)printf(
        "host and device agree: %u runs, %u disagreements, %u records to the sink, %u "
        "checks failed\n",
        runs, disagree, sinks, (uint32_t)check_failures + scen_failures);
    return CHECK_RESULT("host_test") || disagree != 0u || scen_failures != 0u;
}
