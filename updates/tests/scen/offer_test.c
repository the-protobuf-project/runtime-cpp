// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/offer_test.c The repeated offer (service.md section 5,
   messages.md section 1): the same attempt_id with the same manifest is a repeat whatever
   state the first attempt reached, answered ALREADY_ACCEPTED with the state it has now
   before the precheck and the checks of the manifest, and nothing starts; the same id
   with another manifest is ALREADY_EXISTS; a new attempt_id runs an image again, a
   rolled-back one for example. The latest attempt and one of the history (older, compared
   by the digest, the size and the versions). @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"

static scen S;

/** The number of records in the history. */
static uint32_t history_count(void) {
    tpp_updates_record h;
    uint32_t n = 0u;
    while (tpp_updates_history_get(S.u, n, &h) == 0) {
        n++;
    }
    return n;
}

/* The offer of attempt id with the manifest of the scenario, or with a byte of its image
 * digest changed (a record of the history is compared by the digest, the size and the
 * versions). */
static int32_t offer_as(uint32_t id, int changed, tpp_updates_reply *r) {
    uint8_t body[108];
    memcpy(body, S.body, 108);
    if (changed) {
        body[20] ^= 1u;
    }
    return tpp_updates_offer(S.u, id, body, 108u, FAKE_KEY_ID, S.sig, 64u, 0u, r);
}

/* A repeat of attempt id, which is in state want: ALREADY_ACCEPTED with that state,
 * chunk_size 0, nothing written, also with a precheck that says BUSY and after a restart.
 */
static void repeat_after_end(uint32_t id, uint32_t want, uint32_t offset) {
    tpp_updates_reply r;
    const uint32_t n = history_count();
    const tpp_updates_status before = scen_status(&S);
    for (int pass = 0; pass < 2; pass++) {
        S.d.h.gate = pass == 0 ? TPP_UPDATES_GATE_OK : TPP_UPDATES_GATE_BUSY;
        CHECK(offer_as(id, 0, &r) == 0 &&
              r.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED && r.state == want &&
              r.reason == 0u);
        CHECK(r.chunk_size == 0u && r.offset == offset && r.current_attempt_id == 0u &&
              r.retry_after_s == 0u);
        CHECK(offer_as(id, 1, &r) == TPP_UPDATES_E_ALREADY_EXISTS);
    }
    S.d.h.gate = TPP_UPDATES_GATE_OK;
    CHECK(history_count() == n && scen_status(&S).state == before.state &&
          scen_status(&S).attempt_id == before.attempt_id);
}

/* Runs the scenario to its end, in state want. */
static void ended(const run_def *def, uint32_t want) {
    CHECK(run_setup(&S, def, FAKE_BOOT_ESP, 1024u) == 0);
    CHECK(scen_host(&S) == SCEN_ENDED && scen_status(&S).state == want &&
          scen_status(&S).attempt_id == 7u);
}

/** After a confirmed attempt, its offer is answered with its state, also after a restart.
 */
static void after_confirmed(void) {
    ended(&kRuns[4], TPP_UPDATES_STATE_CONFIRMED);
    repeat_after_end(7u, TPP_UPDATES_STATE_CONFIRMED, S.new_size);
    CHECK(scen_restart(&S, TPP_UPDATES_RESET_POWER_ON, 0) == 0);
    repeat_after_end(7u, TPP_UPDATES_STATE_CONFIRMED, S.new_size);
    scen_free(&S);
}

/** After a rollback, a repeat of the offer gets its state, and the same image is a new
 * attempt that runs. */
static void after_rolled_back(void) {
    tpp_updates_reply r;
    ended(&kRuns[6], TPP_UPDATES_STATE_ROLLED_BACK);
    repeat_after_end(7u, TPP_UPDATES_STATE_ROLLED_BACK, scen_status(&S).offset);
    S.d.h.health = TPP_UPDATES_HEALTH_OK,
    S.attempt = 8u; /* the image again is a new attempt: it runs, and the first stays what
                       it was */
    CHECK(scen_host(&S) == SCEN_ENDED &&
          scen_status(&S).state == TPP_UPDATES_STATE_CONFIRMED &&
          scen_status(&S).attempt_id == 8u && scen_running_new(&S));
    repeat_after_end(8u, TPP_UPDATES_STATE_CONFIRMED, S.new_size);
    CHECK(offer_as(7u, 0, &r) == 0 &&
          r.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          r.state == TPP_UPDATES_STATE_ROLLED_BACK &&
          r.chunk_size == 0u); /* in the history now */
    CHECK(offer_as(7u, 1, &r) == TPP_UPDATES_E_ALREADY_EXISTS);
    scen_free(&S);
}

/** After a failure, a repeat of the offer gets its state, and a new attempt is accepted
 * and confirmed. */
static void after_failed(void) {
    tpp_updates_reply r;
    ended(&kRuns[12], TPP_UPDATES_STATE_FAILED);
    repeat_after_end(7u, TPP_UPDATES_STATE_FAILED, scen_status(&S).offset);
    S.corrupt = 0u, S.attempt = 8u;
    CHECK(offer_as(8u, 0, &r) == 0 && r.decision == TPP_UPDATES_DECISION_ACCEPTED &&
          r.state == TPP_UPDATES_STATE_OFFERED && r.offset == 0u && r.chunk_size == 192u);
    CHECK(offer_as(7u, 0, &r) == 0 &&
          r.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          r.state == TPP_UPDATES_STATE_FAILED); /* the record of 7 is the history's now */
    CHECK(offer_as(7u, 1, &r) == TPP_UPDATES_E_ALREADY_EXISTS);
    CHECK(offer_as(8u, 0, &r) == 0 &&
          r.decision == TPP_UPDATES_DECISION_ALREADY_ACCEPTED &&
          r.state == TPP_UPDATES_STATE_OFFERED &&
          r.chunk_size == 192u); /* a live repeat: chunk size, offset */
    CHECK(offer_as(8u, 1, &r) == TPP_UPDATES_E_ALREADY_EXISTS);
    CHECK(scen_host(&S) == SCEN_ENDED &&
          scen_status(&S).state == TPP_UPDATES_STATE_CONFIRMED &&
          scen_status(&S).attempt_id == 8u);
    scen_free(&S);
}

/** Runs the scenarios of an offer after an attempt ended; 0 when every check passes. */
int main(void) {
    after_confirmed();
    after_rolled_back();
    after_failed();
    check_failures += (int)scen_failures;
    return CHECK_RESULT("offer_test");
}
