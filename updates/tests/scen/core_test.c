// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/core_test.c The device core without a cut: every scenario of
 * tests.md section 3 on every boot profile that can try a slot, with the invariants
 * checked at the end. @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"

static scen S;

/** Runs scenario r on one boot profile and erase size; it must end, and keep the
 * invariants. */
static void one(const run_def *r, uint32_t profile, uint32_t erase) {
    uint32_t res, before = scen_failures;
    if (run_setup(&S, r, profile, erase) != 0) {
        check_fail(__FILE__, __LINE__, "setup");
        return;
    }
    res = scen_host(&S);
    if (res != SCEN_ENDED) {
        printf("  %s (profile %u, erase %u): result %u\n", r->name, profile, erase, res);
    }
    CHECK(res ==
          SCEN_ENDED); /* SCEN_STUCK: the run reached its bound on steps or restarts */
    scen_invariants(&S, r->name);
    run_check_end(&S, r, 0);
    if (scen_failures != before) {
        printf("  in %s (profile %u)\n", r->name, profile);
    }
    scen_free(&S);
}

/** Runs every run of the table for every boot profile; 0 when every check passes. */
int main(void) {
    for (uint32_t p = FAKE_BOOT_ESP; p <= FAKE_BOOT_MCUBOOT; p++) {
        for (uint32_t i = 0u; i < kRunCount; i++) {
            one(&kRuns[i], p, 1024u);
        }
    }
    check_failures += (int)scen_failures;
    return CHECK_RESULT("core_test");
}
