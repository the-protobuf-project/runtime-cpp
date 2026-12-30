// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/bound_test.c The bounds of invariant I10 (tests.md section 2)
   work, without a change of the core: platforms that are faulty in a way that makes a
   correct core restart without end, or never succeed in restarting, make the suite report
   the failure at once (SCEN_STUCK, which every suite counts as "invariant I10") and never
   hang. The test passes when the failure is reported. (1) The boot mark is lost
   (mark_trial answers OK and does nothing) and the updater offers again at every end:
   each attempt asks one restart and ends NOT_SWITCHED, and the bound on the restarts of
   the core (SCEN_MAX_ASKED) stops the run. (2) The platform cannot restart: the core asks
   again every second and the bound on steps (SCEN_MAX_STEPS) stops the run. (3) A
   bootloader that never reverts a trial: the core makes at most two restarts and ends the
   attempt, so there is no loop to report; the run ends cleanly and this is checked too.
   @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"

static scen S;
static const run_def kPlain = {"bound", 4096u,         0u, 0u, 0u, 0u, 0u,
                               0u,      END_CONFIRMED, 0u, 0u, 0u};

/** A boot loader that loses the trial mark: an updater that offers again at each end
 * stops within its bound. */
static void lost_mark(uint32_t profile) {
    uint32_t res = SCEN_ENDED, attempts = 0u;
    CHECK(run_setup(&S, &kPlain, profile, 1024u) == 0);
    S.d.boot.lose_mark = 1u;
    while (res == SCEN_ENDED &&
           attempts < 50u) { /* an updater that offers again at every end */
        res = scen_host(&S);
        if (res == SCEN_ENDED) {
            S.attempt++, attempts++;
        }
    }
    printf(
        "  lost mark, profile %u: result %u after %u attempts, restarts asked %u, steps "
        "%u\n",
        profile, res, attempts, S.asked, S.steps);
    CHECK(res == SCEN_STUCK && S.asked == SCEN_MAX_ASKED + 1u &&
          S.steps < SCEN_MAX_STEPS &&
          attempts == SCEN_MAX_ASKED); /* reported I10, and quickly */
    scen_free(&S);
}

/** A platform that cannot restart: the run reaches its bound on steps, without a restart.
 */
static void no_restart(uint32_t profile) {
    CHECK(run_setup(&S, &kPlain, profile, 1024u) == 0);
    S.d.boot.no_reboot = 1u;
    const uint32_t res = scen_host(&S);
    printf(
        "  a platform that cannot restart, profile %u: result %u, steps %u, restarts "
        "%u\n",
        profile, res, S.steps, S.d.boot.reboots);
    CHECK(res == SCEN_STUCK && S.steps > SCEN_MAX_STEPS && S.d.boot.reboots == 0u);
    scen_free(&S);
}

/** A trial that never ends: the core rolls back after the health check fails, asked at
 * most twice. */
static void stuck_trial(uint32_t profile) {
    const run_def r = {"bound, stuck",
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
    CHECK(run_setup(&S, &r, profile, 1024u) == 0);
    S.d.boot.stuck_trial = 1u;
    CHECK(scen_host(&S) == SCEN_ENDED && S.asked <= 2u);
    scen_free(&S);
}

/** Runs the bounds scenarios for every boot profile; 0 when every check passes. */
int main(void) {
    for (uint32_t p = FAKE_BOOT_ESP; p <= FAKE_BOOT_MCUBOOT; p++) {
        lost_mark(p), no_restart(p), stuck_trial(p);
    }
    check_failures += (int)scen_failures;
    return CHECK_RESULT("bound_test");
}
