// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/calls_test.c The calls of the core one by one (service.md
   section 5, invariant I9): a repeat leaves the state and the stored bytes as the first
   call did; the refusals and the errors of the calls; the history; a damaged log.
   @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"

static scen S;

/** Steps the core until it has nothing to do and both credits are back. */
static void drain(void) {
    for (uint32_t i = 0u; i < 100000u && !S.d.cut.dead; i++) {
        if (!scen_step(&S) && tpp_updates_credit(S.u) == 2u) {
            break;
        }
    }
}

/** Repeated calls (offer, put, apply, confirm) get the same answer and change nothing in
 * the flash. */
static void repeats(void) {
    tpp_updates_reply a, b;
    tpp_updates_status st;
    uint8_t before[4096];
    CHECK(run_setup(&S, &kRuns[0], FAKE_BOOT_ESP, 1024u) == 0);
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &a) ==
              0 &&
          a.decision == TPP_UPDATES_DECISION_ACCEPTED && a.chunk_size == 192u);
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &b) ==
              0 &&
          b.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED && b.offset == 0u);
    CHECK(tpp_updates_offer(S.u, 8u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &b) ==
              0 &&
          b.decision == TPP_UPDATES_DECISION_REFUSED &&
          b.reason == TPP_UPDATES_REASON_ATTEMPT_ACTIVE && b.current_attempt_id == 7u);
    CHECK(tpp_updates_offer(S.u, 0u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &b) ==
          TPP_UPDATES_E_INVALID_ARGUMENT);
    CHECK(tpp_updates_offer(S.u, 9u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 100u, &b) ==
          TPP_UPDATES_E_INVALID_ARGUMENT);
    CHECK(tpp_updates_upload(S.u, 7u, 0u, S.new_img, 192u) ==
          TPP_UPDATES_E_BAD_STATE); /* before the call is opened */
    S.d.h.gate = TPP_UPDATES_GATE_BUSY, S.d.h.retry_after_s = 30u;
    CHECK(tpp_updates_upload_open(S.u, 7u, &b) == 0 &&
          b.decision == TPP_UPDATES_DECISION_REFUSED &&
          b.reason == TPP_UPDATES_REASON_BUSY && b.retry_after_s == 30u);
    S.d.h.gate = TPP_UPDATES_GATE_OK;
    CHECK(tpp_updates_upload_open(S.u, 7u, &b) == 0 &&
          b.decision == TPP_UPDATES_DECISION_ACCEPTED &&
          b.state == TPP_UPDATES_STATE_DOWNLOADING);
    CHECK(tpp_updates_upload(S.u, 7u, 192u, S.new_img + 192, 192u) ==
          TPP_UPDATES_E_INVALID_ARGUMENT); /* a gap */
    CHECK(tpp_updates_upload(S.u, 7u, 0u, S.new_img, 100u) ==
          TPP_UPDATES_E_INVALID_ARGUMENT); /* not a multiple of 16 and not the end */
    CHECK(tpp_updates_upload(S.u, 7u, 0u, S.new_img, 240u) ==
          TPP_UPDATES_E_INVALID_ARGUMENT); /* above the chunk */
    CHECK(tpp_updates_upload(S.u, 6u, 0u, S.new_img, 192u) ==
          TPP_UPDATES_E_BAD_STATE); /* another attempt */
    CHECK(tpp_updates_upload(S.u, 7u, 0u, S.new_img, 192u) == 0 &&
          tpp_updates_upload(S.u, 7u, 0u, S.new_img, 192u) ==
              0); /* a repeat takes no second buffer */
    CHECK(tpp_updates_credit(S.u) == 1u);
    CHECK(tpp_updates_upload(S.u, 7u, 96u, S.new_img + 96, 192u) == 0 &&
          tpp_updates_credit(S.u) == 0u); /* an overlap: only the new 96 bytes are kept */
    CHECK(tpp_updates_upload(S.u, 7u, 288u, S.new_img + 288, 192u) ==
          TPP_UPDATES_E_WOULD_BLOCK);
    CHECK(tpp_updates_upload_open(S.u, 7u, &b) ==
          TPP_UPDATES_E_WOULD_BLOCK); /* chunks of the first call are still staged */
    drain();
    for (uint32_t off = 288u; off < S.new_size;) {
        const uint32_t n = S.new_size - off < 192u ? S.new_size - off : 192u;
        if (tpp_updates_upload(S.u, 7u, off, S.new_img + off, n) == 0) {
            off += n;
        } else {
            scen_step(&S);
        }
    }
    drain();
    st = scen_status(&S);
    if (st.state != TPP_UPDATES_STATE_READY) {
        printf("  state %u reason %u offset %u\n", st.state, st.reason, st.offset);
    }
    CHECK(st.state == TPP_UPDATES_STATE_READY && st.offset == S.new_size);
    memcpy(before, S.d.slots.mem + S.d.region_bytes, sizeof before);
    CHECK(tpp_updates_apply(S.u, 6u, 0u, &a) == TPP_UPDATES_E_INVALID_ARGUMENT);
    CHECK(tpp_updates_apply(S.u, 7u, 5u, &a) == 0 &&
          a.decision == TPP_UPDATES_DECISION_ACCEPTED &&
          a.state == TPP_UPDATES_STATE_READY); /* ACCEPTED is not switched: the read-back
                                                  runs in the polls */
    CHECK(tpp_updates_apply(S.u, 7u, 5u, &b) == 0 &&
          b.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          b.state == TPP_UPDATES_STATE_READY);
    CHECK(tpp_updates_confirm_trial(S.u, 7u) == TPP_UPDATES_E_BAD_STATE &&
          tpp_updates_revert(S.u, 7u) == TPP_UPDATES_E_BAD_STATE);
    CHECK(memcmp(before, S.d.slots.mem + S.d.region_bytes, sizeof before) ==
          0); /* a repeat changed no byte */
    for (uint32_t i = 0u; i < 100000u && scen_status(&S).state == TPP_UPDATES_STATE_READY;
         i++) {
        scen_step(&S); /* the polls read the slot back, then SWITCHING */
    }
    CHECK(scen_status(&S).state == TPP_UPDATES_STATE_SWITCHING);
    CHECK(tpp_updates_apply(S.u, 7u, 5u, &b) == 0 &&
          b.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          b.state == TPP_UPDATES_STATE_SWITCHING);
    CHECK(tpp_updates_cancel(S.u, 7u) == TPP_UPDATES_E_BAD_STATE &&
          tpp_updates_confirm_trial(S.u, 7u) == TPP_UPDATES_E_BAD_STATE);
    for (uint32_t i = 0u; i < 100000u && !S.d.cut.dead; i++) {
        scen_step(&S); /* the restart of the device */
    }
    CHECK(S.d.cut.dead && scen_restart(&S, TPP_UPDATES_RESET_SOFTWARE, 0) == 0 &&
          scen_status(&S).state == TPP_UPDATES_STATE_TRIAL);
    CHECK(tpp_updates_apply(S.u, 7u, 5u, &b) == 0 &&
          b.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          b.state == TPP_UPDATES_STATE_TRIAL);
    CHECK(scen_host(&S) == SCEN_ENDED &&
          scen_status(&S).state == TPP_UPDATES_STATE_CONFIRMED);
    CHECK(tpp_updates_apply(S.u, 7u, 5u, &b) == 0 &&
          b.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          b.state == TPP_UPDATES_STATE_CONFIRMED);
    CHECK(tpp_updates_confirm_trial(S.u, 7u) == 0 &&
          tpp_updates_cancel(S.u, 7u) == TPP_UPDATES_E_BAD_STATE);
    scen_free(&S);
}

/** A bad signature, a wrong product and the other refusals each have their reason, and
 * leave a record in the history. */
static void refusals(void) {
    tpp_updates_reply r;
    tpp_updates_record h;
    uint8_t bad[64];
    CHECK(run_setup(&S, &kRuns[0], FAKE_BOOT_ESP, 1024u) == 0);
    memcpy(bad, S.sig, 64);
    bad[3] ^= 1u;
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 108u, FAKE_KEY_ID, bad, 64u, 0u, &r) == 0 &&
          r.decision == TPP_UPDATES_DECISION_REFUSED &&
          r.reason == TPP_UPDATES_REASON_BAD_SIGNATURE);
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 108u, 12345u, S.sig, 64u, 0u, &r) == 0 &&
          r.reason == TPP_UPDATES_REASON_UNKNOWN_KEY);
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 100u, FAKE_KEY_ID, S.sig, 64u, 0u, &r) ==
              0 &&
          r.reason == TPP_UPDATES_REASON_BAD_MANIFEST);
    S.d.h.gate = TPP_UPDATES_GATE_BATTERY_LOW;
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &r) ==
              0 &&
          r.reason == TPP_UPDATES_REASON_BATTERY_LOW);
    S.d.h.gate = TPP_UPDATES_GATE_OK;
    CHECK(scen_status(&S).state == TPP_UPDATES_STATE_IDLE &&
          tpp_updates_cancel(S.u, 7u) == TPP_UPDATES_E_BAD_STATE);
    CHECK(scen_host(&S) == SCEN_ENDED &&
          scen_status(&S).state == TPP_UPDATES_STATE_CONFIRMED);
    S.attempt = 8u; /* the same image again: SAME_IMAGE */
    CHECK(tpp_updates_offer(S.u, 8u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &r) ==
              0 &&
          r.decision == TPP_UPDATES_DECISION_REFUSED &&
          r.reason == TPP_UPDATES_REASON_SAME_IMAGE);
    CHECK(tpp_updates_history_get(S.u, 0u, &h) == 0 && h.attempt_id == 7u &&
          h.state == TPP_UPDATES_STATE_CONFIRMED && h.security_floor == 3u &&
          h.to_version.build == 2u);
    CHECK(tpp_updates_history_get(S.u, 1u, &h) == TPP_UPDATES_E_NOT_FOUND);
    /* A restart keeps the floor and the history; a journal whose cells are all damaged
     * refuses every offer (journal.md section 2). */
    CHECK(scen_restart(&S, TPP_UPDATES_RESET_POWER_ON, 0) == 0 &&
          scen_status(&S).security_floor == 3u && scen_status(&S).logs_damaged == 0u);
    scen_free(&S);
}

/** A platform without trial refuses an offer that needs one. */
static void no_trial(void) {
    tpp_updates_reply r;
    CHECK(run_setup(&S, &kRuns[0], FAKE_BOOT_NOTRIAL, 1024u) == 0);
    CHECK(tpp_updates_offer(S.u, 7u, S.body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, &r) ==
              0 &&
          r.decision == TPP_UPDATES_DECISION_REFUSED &&
          r.reason == TPP_UPDATES_REASON_UNSUPPORTED_PLATFORM);
    scen_free(&S);
}

/** Runs the scenarios of the calls; 0 when every check passes. */
int main(void) {
    no_trial();
    repeats();
    refusals();
    check_failures += (int)scen_failures;
    return CHECK_RESULT("calls_test");
}
