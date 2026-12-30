// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/powercut_test.c The exhaustive power-cut suite of tests.md
   section 3: a cut at every durable operation of every scenario in three modes (BEFORE,
   TORN in three forms, AFTER), a restore after each with the invariants of section 2
   checked, and the run taken to its end; the families: the twelve scenarios at an erase
   unit of 1 KiB on two boot profiles, the plain update at 256 bytes and 128 KiB, and a
   second cut inside the recovery of a first. The last line counts what was tried.
   @ingroup updates_tests */
#include <stdio.h>
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"
#include "powercut_test_rig.h"
/** Runs the power cut sweeps for every boot profile and erase unit; 0 when every check
 * passes. */
int main(void) {
    for (uint32_t p = FAKE_BOOT_ESP; p <= FAKE_BOOT_MCUBOOT; p++) {
        for (uint32_t i = 0u; i < kRunCount; i++) {
            sweep(&kRuns[i], p, 1024u);
        }
        sweep(&kRuns[0], p, 256u);
        sweep(&kRuns[0], p, 131072u);
        sweep(&kRuns[1], p, 131072u);
        second(p);
        for (uint32_t i = 0u; i < kRunCount; i++) {
            core_only_family(&kRuns[i], p);
        }
        for (uint32_t i = 0u; i < kRunCount; i++) {
            if (kRuns[i].end == END_CONFIRMED && !kRuns[i].mark_fail) {
                readback_family(&kRuns[i], p);
            }
        }
    }
    (void)printf(
        "powercut: read-back family: %u cuts, %u ended CONFIRMED with the read-back from "
        "the start\n",
        rb_total, rb_ok);
    (void)printf(
        "  largest run: %u steps (bound %u), %u restarts asked by the core (bound "
        "%u)%s\n",
        max_steps, SCEN_MAX_STEPS, max_asked, SCEN_MAX_ASKED,
        stopped ? "; STOPPED EARLY after the failures above" : "");
    (void)printf("powercut: %u runs, cuts tried %u, restores %u, invariant failures %u\n",
                 n_runs, n_cuts_fired, n_restores, scen_failures);
    check_failures += (int)scen_failures;
    return CHECK_RESULT("powercut_test");
}
