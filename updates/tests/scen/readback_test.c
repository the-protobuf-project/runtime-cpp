// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/readback_test.c The read-back of ApplyUpdate in the polls
   (states.md section 2, rows 9 to 11; journal.md section 5): the call answers ACCEPTED
   with the state READY after the cheap checks only, a repeat is ALREADY_ACCEPTED while
   the read-back runs, a cancel clears it, a slot that changed ends the attempt in the
   polls, and a refusal of the gate leaves READY alone. @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/rec/rec.h"
#include "updates/tests/scen/runs.h"

static scen S;
static rec_log Log;

/** Runs scenario r until the image is ready to apply. */
static void to_ready(const run_def *r) {
    CHECK(run_setup(&S, r, FAKE_BOOT_ESP, 1024u) == 0);
    S.stop_ready = 1u;
    CHECK(scen_host(&S) == SCEN_READY);
    S.stop_ready = 0u;
}

/** Polls the core until it leaves READY; the number of polls. */
static uint32_t polls_until_left(void) {
    uint32_t n = 0u;
    while (n < 100000u && scen_status(&S).state == TPP_UPDATES_STATE_READY) {
        scen_step(&S), n++;
    }
    return n;
}

/** The read-back of the image is spread over the polls, in blocks, and nothing restarts
 * before it ends. */
static void in_the_polls(void) {
    tpp_updates_reply a;
    uint32_t before, calls, n;
    scen_wrap = rec_wrap;
    rec_start(&Log);
    to_ready(&kRuns[0]);
    before = Log.count;
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_ACCEPTED &&
          a.state == TPP_UPDATES_STATE_READY);
    calls = Log.count - before;
    printf("  the call of apply made %u calls to the platform\n", calls);
    CHECK(calls <
          16u); /* a read-back of 16 KiB in blocks of 256 would make more than 128 */
    CHECK(S.d.boot.reboots == 0u && scen_status(&S).state == TPP_UPDATES_STATE_READY);
    n = polls_until_left();
    printf("  the read-back took %u polls\n", n);
    CHECK(n >= 16384u / 256u && scen_status(&S).state == TPP_UPDATES_STATE_SWITCHING);
    scen_wrap = NULL;
    scen_free(&S);
}

/** A cancel during the read-back ends the attempt as cancelled, and the read-back does
 * not go on. */
static void cancel_clears(void) {
    tpp_updates_reply a;
    tpp_updates_boot_info bi;
    to_ready(&kRuns[0]);
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_ACCEPTED);
    for (uint32_t i = 0u; i < 5u; i++) {
        scen_step(&S);
    }
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          a.state == TPP_UPDATES_STATE_READY);
    CHECK(tpp_updates_cancel(S.u, 7u) == 0 &&
          scen_status(&S).state == TPP_UPDATES_STATE_FAILED &&
          scen_status(&S).reason == TPP_UPDATES_REASON_CANCELLED);
    for (uint32_t i = 0u; i < 200u; i++) {
        scen_step(&S);
    }
    memset(&bi, 0, sizeof bi);
    bi.struct_size = (uint32_t)sizeof bi, bi.abi_version = TPP_UPDATES_ABI_VERSION;
    S.d.boot.ops.info(S.d.boot.ops.user, &bi);
    CHECK(scen_status(&S).state == TPP_UPDATES_STATE_FAILED &&
          bi.trial != TPP_UPDATES_TRIAL_PENDING && S.d.boot.reboots == 0u &&
          !scen_running_new(&S)); /* the read-back did not go on */
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == TPP_UPDATES_E_BAD_STATE);
    scen_free(&S);
}

/** A byte of the slot changed after the check is a digest mismatch, and nothing restarts.
 */
static void slot_changed(void) {
    tpp_updates_reply a;
    to_ready(&kRuns[0]);
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_ACCEPTED);
    S.d.slots.mem[S.d.region_bytes + 9000u] ^=
        0x10u; /* a flash fault after the image was checked */
    polls_until_left();
    CHECK(scen_status(&S).state == TPP_UPDATES_STATE_FAILED &&
          scen_status(&S).reason == TPP_UPDATES_REASON_DIGEST_MISMATCH);
    CHECK(S.d.boot.reboots == 0u && !scen_running_new(&S));
    scen_invariants(&S, "slot changed");
    scen_free(&S);
}

/** A busy precheck refuses the apply with a retry time and reads nothing back; the next
 * apply goes through. */
static void gate(void) {
    tpp_updates_reply a;
    to_ready(&kRuns[0]);
    S.d.h.gate = TPP_UPDATES_GATE_BUSY, S.d.h.retry_after_s = 20u;
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_REFUSED &&
          a.reason == TPP_UPDATES_REASON_BUSY && a.retry_after_s == 20u);
    for (uint32_t i = 0u; i < 50u; i++) {
        scen_step(&S);
    }
    CHECK(scen_status(&S).state == TPP_UPDATES_STATE_READY &&
          S.d.boot.reboots == 0u); /* nothing read back, nothing started */
    S.d.h.gate = TPP_UPDATES_GATE_OK;
    CHECK(tpp_updates_apply(S.u, 7u, 0u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_ACCEPTED &&
          a.state == TPP_UPDATES_STATE_READY);
    CHECK(scen_host(&S) == SCEN_ENDED &&
          scen_status(&S).state == TPP_UPDATES_STATE_CONFIRMED);
    scen_free(&S);
}

/** Runs the readback scenarios; 0 when every check passes. */
int main(void) {
    in_the_polls();
    cancel_clears();
    slot_changed();
    gate();
    check_failures += (int)scen_failures;
    return CHECK_RESULT("readback_test");
}
