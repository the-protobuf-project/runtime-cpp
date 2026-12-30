// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/powercut_test_rig.h The rig of powercut_test.c: its
 * constants, types and helpers, apart from its tests. @ingroup updates_tests */
#ifndef UPDATES_TESTS_SCEN_POWERCUT_TEST_RIG_H_
#define UPDATES_TESTS_SCEN_POWERCUT_TEST_RIG_H_

#include <stdio.h>
#include <string.h>
#include "updates/tests/check.h"
#include "updates/tests/scen/runs.h"

static scen S; /**< The scenario of the run. */
/** What the suite counts: runs, cuts, restores, cuts that fired, ends by kind, and the
 * rest of its report. */
static uint32_t n_runs, n_cuts, n_restores, n_cuts_fired, n_ends[64], core_only,
    max_steps, max_asked, stopped, rb_total, rb_ok;
/** A run that reaches the bound on steps or on restarts counts as an invariant failure.
 * After this many failures the suite stops: a broken core fails every run. */
#define STOP_AFTER 100u

/** Where and how a power cut comes: the operation, the mode and its variant. */
typedef struct plan {
    uint32_t at, mode, variant;
} plan;
static const plan kNone = {0u, FAKE_CUT_NONE, 0u}; /**< No cut. */

/** True for the ends a power cut may cause: a rollback before the switch or in the trial,
 * a boot or store error. */
static inline int allowed(uint32_t state, uint32_t reason) {
    return (state == TPP_UPDATES_STATE_ROLLED_BACK &&
            (reason == TPP_UPDATES_REASON_NOT_SWITCHED ||
             reason == TPP_UPDATES_REASON_TRIAL_RESET)) ||
           (state == TPP_UPDATES_STATE_FAILED &&
            (reason == TPP_UPDATES_REASON_BOOT_ERROR ||
             reason == TPP_UPDATES_REASON_STORE_ERROR));
}

/** One run: p1 cuts the scenario, p2 the recovery of the first cut; the run is taken to
 * its end, again through restores until it is CONFIRMED where the scenario says so. */
static inline void run_plan(const run_def *r, uint32_t profile, uint32_t erase, plan p1,
                            plan p2, uint32_t *ops) {
    uint32_t res, guard = 0u, before = scen_failures;
    char where[96];
    where[0] = '\0';
    if (scen_failures >= STOP_AFTER) {
        stopped = 1u;
        return;
    }
    if (run_setup(&S, r, profile, erase) != 0) {
        scen_fail(__FILE__, __LINE__, "setup");
        return;
    }
    fake_cut_arm(&S.d.cut, p1.at, p1.mode, p1.variant);
    n_runs++;
    res = scen_host(&S);
    while (res == SCEN_CUT && guard < 6u) {
        (void)snprintf(where, sizeof where, "%s p%u e%u cut %u/%u/%u then %u/%u", r->name,
                       profile, erase, p1.at, p1.mode, p1.variant, p2.at, p2.mode);
        n_cuts++, n_cuts_fired++;
        fake_cut_arm(&S.d.cut, guard == 0u ? p2.at : 0u, guard == 0u ? p2.mode : 0u,
                     guard == 0u ? p2.variant : 0u);
        guard++;
        if (scen_restart(&S,
                         core_only ? FAKE_RESTART_CORE_ONLY : TPP_UPDATES_RESET_POWER_ON,
                         0) != 0) {
            scen_fail(__FILE__, __LINE__, "restart");
        }
        n_restores++;
        scen_invariants(&S, where);
        res = scen_host(&S);
    }
    if (ops != NULL) {
        *ops = S.d.cut.count;
    }
    if (S.steps > max_steps) {
        max_steps = S.steps;
    }
    if (S.asked > max_asked) {
        max_asked = S.asked;
    }
    if (res != SCEN_ENDED && scen_failures < 20u) {
        (void)printf("  result %u at %s (steps %u, restarts asked %u)\n", res, where,
                     S.steps, S.asked);
    }
    if (res != SCEN_ENDED) {
        scen_fail(__FILE__, __LINE__,
                  res == SCEN_STUCK
                      ? "the run reached its bound on steps or restarts: invariant I10"
                      : "the run did not end");
    }
    for (uint32_t tries = 0u; res == SCEN_ENDED && r->end == END_CONFIRMED && tries < 4u;
         tries++) { /* an end that the cut explains: the updater offers again */
        const tpp_updates_status st = scen_status(&S);
        if (st.state == TPP_UPDATES_STATE_CONFIRMED) {
            break;
        }
        n_ends[(st.state * 8u + st.reason) % 64u]++;
        if (!allowed(st.state, st.reason)) {
            (void)printf("  end %u/%u at %s\n", st.state, st.reason, where),
                scen_fail(__FILE__, __LINE__, "an end that no cut explains");
        }
        S.attempt++;
        fake_cut_arm(&S.d.cut, 0u, 0u, 0u);
        res = scen_host(&S);
    }
    scen_invariants(&S, "end");
    run_check_end(&S, r, p1.at != 0u);
    if (scen_failures != before) {
        (void)printf("  in %s p%u e%u cut %u/%u/%u then %u/%u/%u\n", r->name, profile,
                     erase, p1.at, p1.mode, p1.variant, p2.at, p2.mode, p2.variant);
    }
    scen_free(&S);
}

/** Every operation k of a scenario in every mode. */
static inline void sweep(const run_def *r, uint32_t profile, uint32_t erase) {
    uint32_t total = 0u;
    run_plan(r, profile, erase, kNone, kNone, &total);
    SCEN_CHECK(total > 5u);
    for (uint32_t k = 1u; k <= total; k++) {
        run_plan(r, profile, erase, (plan){k, FAKE_CUT_BEFORE, 0u}, kNone, NULL);
        for (uint32_t v = 0u; v < 3u; v++) {
            run_plan(r, profile, erase, (plan){k, FAKE_CUT_TORN, v}, kNone, NULL);
        }
        run_plan(r, profile, erase, (plan){k, FAKE_CUT_AFTER, 0u}, kNone, NULL);
    }
    (void)printf("  %s, profile %u, erase %u: %u operations\n", r->name, profile, erase,
                 total);
}

/** A second cut inside the recovery of the first: the first 12 operations after it, over
 * the update of 4 KiB. */
static inline void second(uint32_t profile) {
    static const run_def kSmall = {"two cuts, 4 KiB", 4096u, 0u, 0u, 0u, 0u, 0u, 0u,
                                   END_CONFIRMED,     0u,    0u, 0u};
    static const uint32_t kModes[3] = {FAKE_CUT_BEFORE, FAKE_CUT_TORN, FAKE_CUT_AFTER};
    uint32_t total = 0u;
    run_plan(&kSmall, profile, 1024u, kNone, kNone, &total);
    for (uint32_t k = 1u; k <= total; k++) {
        for (uint32_t m1 = 0u; m1 < 3u; m1++) {
            for (uint32_t j = 1u; j <= 12u; j++) {
                for (uint32_t m2 = 0u; m2 < 3u; m2++) {
                    run_plan(&kSmall, profile, 1024u, (plan){k, kModes[m1], 1u},
                             (plan){j, kModes[m2], 1u}, NULL);
                }
            }
        }
    }
    (void)printf("  two cuts, profile %u: %u operations of the first, 12 of the second\n",
                 profile, total);
}

/** The program restarts without a reset of the device at every operation: the platform
 * keeps what it had (a trial pending, an image on trial), which only this makes visible.
 */
static inline void core_only_family(const run_def *r, uint32_t profile) {
    uint32_t total = 0u;
    core_only = 1u;
    run_plan(r, profile, 1024u, kNone, kNone, &total);
    for (uint32_t k = 1u; k <= total; k++) {
        run_plan(r, profile, 1024u, (plan){k, FAKE_CUT_BEFORE, 0u}, kNone, NULL);
        run_plan(r, profile, 1024u, (plan){k, FAKE_CUT_TORN, 1u}, kNone, NULL);
        run_plan(r, profile, 1024u, (plan){k, FAKE_CUT_AFTER, 0u}, kNone, NULL);
    }
    core_only = 0u;
    (void)printf("  %s, profile %u, restart without a reset: %u operations\n", r->name,
                 profile, total);
}

/** A cut at every step of the read-back of ApplyUpdate (states.md section 2, row 9): the
   poll count of an uncut run is N; for each k from 1 to N the power goes before the k-th
   poll. The core must be READY again, with no trial pending, and the new apply must read
   the whole image again: the polls after the cut are N, whatever k. */
static inline void readback_family(const run_def *r, uint32_t profile) {
    uint32_t n = 0u, ok = 0u;
    if (run_setup(&S, r, profile, 1024u) != 0) {
        scen_fail(__FILE__, __LINE__, "setup");
        return;
    }
    SCEN_CHECK(scen_host(&S) == SCEN_ENDED);
    n = S.readback_polls;
    scen_free(&S);
    SCEN_CHECK(n >= 1u); /* the image of one byte is one block */
    for (uint32_t k = 1u; k <= n; k++) {
        const uint32_t before = scen_failures;
        if (run_setup(&S, r, profile, 1024u) != 0) {
            scen_fail(__FILE__, __LINE__, "setup");
            return;
        }
        S.cut_after = k;
        n_runs++;
        SCEN_CHECK(scen_host(&S) == SCEN_ENDED && S.cut_done == 1u);
        SCEN_CHECK(S.readback_polls == n); /* the read-back began again at the start */
        scen_invariants(&S, "read-back end");
        run_check_end(&S, r, 0);
        if (scen_failures == before) {
            ok++;
        } else {
            (void)printf("  read-back cut %u of %u failed in %s p%u\n", k, n, r->name,
                         profile);
        }
        scen_free(&S);
    }
    n_cuts_fired += n, n_restores += n;
    rb_total += n, rb_ok += ok;
}

#endif  // UPDATES_TESTS_SCEN_POWERCUT_TEST_RIG_H_
