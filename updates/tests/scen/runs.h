// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/scen/runs.h The twelve scenarios of tests.md section 3 as data: what the updater does and what the end must be. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_SCEN_RUNS_H_
#define TPP_UPDATES_TESTS_SCEN_RUNS_H_

#include <stdint.h>

#include "updates/tests/scen/scen.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the end of a scenario must be. */
typedef enum run_end {
    END_CONFIRMED = 1,   /**< CONFIRMED, the new image running, the slot holds the image */
    END_ROLLED_BACK = 2, /**< an end that is not CONFIRMED, the old image running */
    END_FAILED = 3       /**< FAILED with the reason in want, the old image running */
} run_end;

/** One scenario. */
typedef struct run_def {
    const char *name;        /**< what it is */
    uint32_t size;           /**< bytes of the new image */
    uint32_t drop_every;     /**< see scen.drop_every */
    uint32_t cancel_at;      /**< see scen.cancel_at */
    uint32_t corrupt;        /**< see scen.corrupt */
    uint32_t health;         /**< the answer of the health hook (a tpp_updates_health) */
    uint32_t no_confirm;     /**< see scen.no_confirm */
    uint32_t reset_in_trial; /**< see scen.reset_in_trial */
    uint32_t end;            /**< a run_end */
    uint32_t want;           /**< the reason of the end where it is fixed, else 0 */
    uint32_t mark_fail;      /**< 1: the platform's mark_trial takes effect and then fails */
    uint32_t no_resume;      /**< 1: the slot cannot resume (scenario 12): no checkpoint, every restart begins at 0 */
} run_def;

/** The scenarios; the size of 0 for the erase unit is filled by run_size. */
extern const run_def kRuns[];
/** How many. */
extern const uint32_t kRunCount;
/** Bytes of the image of a scenario for an erase unit: sizes of 0 mean the unit itself. */
uint32_t run_size(const run_def *r, uint32_t erase);
/** Sets up s for the run r with the profile and the erase unit and the hooks it needs, without starting the core: 0, or -1. */
int run_configure(scen *s, const run_def *r, uint32_t profile, uint32_t erase);
/** As run_configure, then the first start of the core (scen_restart): 0, or -1. */
int run_setup(scen *s, const run_def *r, uint32_t profile, uint32_t erase);
/** Checks the end of a run: the state, the reason where fixed, the version that runs, the bytes of the slot. cut is 1 when a cut may explain another end. */
void run_check_end(scen *s, const run_def *r, int cut);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_SCEN_RUNS_H_ */
