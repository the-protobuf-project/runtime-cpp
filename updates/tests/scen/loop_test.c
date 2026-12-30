// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/loop_test.c A platform that never reverts a trial, and a
 * restart loop that the core must not make (states.md section 4, rows 2 and 13: one
 * restart, then the attempt ends). @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"

static scen S;

/** One run of the rollback by health failure on a bootloader that keeps the unconfirmed
 * image: the core asks for at most two restarts and the run ends. */
static void stuck(uint32_t profile) {
    const run_def r = {"rollback by health failure, stuck trial",
                       4096u,
                       0u,
                       0u,
                       0u,
                       TPP_UPDATES_HEALTH_FAILED,
                       0u,
                       0u,
                       END_ROLLED_BACK,
                       TPP_UPDATES_REASON_HEALTH_FAILED,
                       0u,
                       0u};
    uint32_t res;
    CHECK(run_setup(&S, &r, profile, 1024u) == 0);
    S.d.boot.stuck_trial = 1u;
    res = scen_host(&S);
    for (uint32_t i = 0u; i < 40u; i++) { /* the device goes on running after the end:
                                             every restart that it asks for is counted */
        for (uint32_t j = 0u; j < 4u && !S.d.cut.dead; j++) {
            scen_step(&S);
        }
        if (S.d.cut.dead && ++S.asked <= 40u) {
            scen_restart(&S, TPP_UPDATES_RESET_SOFTWARE, 0);
        }
    }
    printf("  profile %u: result %u, restarts asked %u\n", profile, res, S.asked);
    CHECK(res == SCEN_ENDED);
    CHECK(S.asked <= 2u);
    CHECK(scen_status(&S).state == TPP_UPDATES_STATE_ROLLED_BACK &&
          scen_status(&S).reason == TPP_UPDATES_REASON_HEALTH_FAILED);
    scen_free(&S);
}

/** Scenario 12: a power cut in the middle of the download on a slot that cannot resume:
 * the device reports offset 0 after the restart and the update still ends CONFIRMED. */
static uint32_t cut_offset(const run_def *r, uint32_t profile, uint32_t *caps) {
    uint32_t res, total;
    tpp_updates_status st;
    CHECK(run_setup(&S, r, profile, 1024u) == 0);
    CHECK(scen_host(&S) == SCEN_ENDED);
    total = S.d.cut.count;
    scen_free(&S);
    CHECK(run_setup(&S, r, profile, 1024u) == 0);
    fake_cut_arm(&S.d.cut, total / 3u, FAKE_CUT_BEFORE, 0u);
    res = scen_host(&S);
    CHECK(res == SCEN_CUT);
    fake_cut_arm(&S.d.cut, 0u, 0u, 0u);
    CHECK(scen_restart(&S, TPP_UPDATES_RESET_POWER_ON, 0) == 0);
    st = scen_status(&S);
    CHECK(st.state == TPP_UPDATES_STATE_DOWNLOADING);
    *caps = st.capabilities;
    CHECK(scen_host(&S) == SCEN_ENDED);
    scen_invariants(&S, "cut");
    run_check_end(&S, r, 1);
    scen_free(&S);
    return st.offset;
}

/** A power cut part way: with resume the upload goes on at its offset, without resume it
 * starts again. */
static void no_resume(uint32_t profile) {
    uint32_t caps0, caps1;
    const uint32_t with = cut_offset(&kRuns[0], profile, &caps1),
                   without = cut_offset(&kRuns[kRunCount - 1u], profile, &caps0);
    printf(
        "  profile %u: a cut at a third of the plain update: offset %u with resume, %u "
        "without\n",
        profile, with, without);
    CHECK(with > 0u && without == 0u && (caps1 & 1u) == 1u && (caps0 & 1u) == 0u &&
          kRuns[kRunCount - 1u].no_resume == 1u);
}

/** Runs the scenarios of a stuck or not resumed loop for every boot profile; 0 when every
 * check passes. */
int main(void) {
    for (uint32_t p = FAKE_BOOT_ESP; p <= FAKE_BOOT_MCUBOOT; p++) {
        stuck(p), no_resume(p);
    }
    check_failures += (int)scen_failures;
    return CHECK_RESULT("loop_test");
}
