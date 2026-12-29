// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/scen/scen.h The scenarios of the device tests (docs/updates/tests.md sections 3 and 5 to 6): one fake device, one core over it, an updater that does what tracking.md section 4 says
   (read the status, resume from the device's offset, apply, confirm), and the invariants of tests.md section 2. A restart throws the RAM of the core and of the fakes away; the
   flash and the bootloader stay. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_SCEN_H_
#define TPP_UPDATES_TESTS_SCEN_H_

#include <stdint.h>

#include "tpp/updates/core.h"
#include "updates/tests/fake/dev.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The checks that failed in the scenario code (scen.c, host.c, invariants.c, runs.c), which a test adds to its own count. */
extern uint32_t scen_failures;
/** Prints a failed check with its place and counts it in scen_failures. */
void scen_fail(const char *file, int line, const char *text);
/** Counts and prints a failed condition. */
#define SCEN_CHECK(c) ((c) ? (void)0 : scen_fail(__FILE__, __LINE__, #c))

/** NULL, or called with the configuration of every start before the core is made: it may replace the tables (see rec.h). */
extern void (*scen_wrap)(tpp_updates_config *c);

/** The most bytes of the new image. */
#define SCEN_MAX_IMAGE 20000u
/** The most iterations of scen_host in one run, over all its calls: a run that reaches it ends as SCEN_STUCK, which every suite counts as an invariant failure. */
#define SCEN_MAX_STEPS 20000u
/** The most restarts that the core may ask for in one run (states.md section 4, row 2: one restart after the switch, then the attempt ends; the longest run asks for one); a device that restarts for ever reaches it. */
#define SCEN_MAX_ASKED 8u
/** The size of the old image. */
#define SCEN_OLD_SIZE 3000u

/** How a run of the updater ended. */
typedef enum scen_result {
    SCEN_ENDED = 1,    /**< the attempt reached an end state */
    SCEN_CUT = 2,      /**< the power was cut; the test restores and goes on */
    SCEN_REFUSED = 3,  /**< the offer was refused; the reason is in refused */
    SCEN_STUCK = 4,    /**< no end after the bound on steps: a failed test */
    SCEN_READY = 5     /**< stop_ready was set and the attempt is READY: the updater did not apply */
} scen_result;

/** One scenario: the device, the core, the images, the manifest and what the updater does. */
typedef struct scen {
    fake_dev d;                          /**< the fake device */
    tpp_updates *u;                      /**< the core, over mem; NULL before the first start */
    uint64_t mem[768];                   /**< the memory of the core */
    uint8_t old_img[SCEN_OLD_SIZE];      /**< the image that runs at the start */
    uint8_t new_img[SCEN_MAX_IMAGE];     /**< the image of the manifest, as the updater has it (the sent bytes may differ: see corrupt) */
    uint8_t body[108], sig[64];          /**< the manifest and its signature */
    uint32_t new_size, erase, profile;   /**< size of the new image, erase unit, boot profile */
    uint32_t attempt;                    /**< the attempt id of the next offer */
    uint32_t corrupt;                    /**< 1: the updater sends one byte that differs from the image of the manifest */
    uint32_t drop_every;                 /**< a session is lost after this many chunks (0: never) */
    uint32_t cancel_at;                  /**< the state in which the updater cancels (0: never); in DOWNLOADING it is after 3 chunks */
    uint32_t no_confirm;                 /**< the updater never confirms */
    uint32_t reset_in_trial;             /**< the device resets (watchdog) once in the trial */
    uint32_t refused;                    /**< the reason of the last refusal */
    uint32_t floor_seen;                 /**< the highest security floor seen so far */
    uint32_t restores;                   /**< starts of the core */
    uint32_t reset_done;                 /**< reset_in_trial was done */
    uint32_t steps;                      /**< iterations of scen_host in this run, over all its calls; a run that reaches SCEN_MAX_STEPS is stuck */
    uint32_t asked;                      /**< restarts that the core asked for in this run (no power cut); a run that reaches SCEN_MAX_ASKED is stuck */
    uint32_t readback_polls;             /**< polls that the updater made in READY since the last apply that started the read-back (ApplyUpdate); a restart sets it to 0 */
    uint32_t cut_after;                  /**< k above 0: the power is cut once, before the k-th poll of the read-back (k = 1 is before the first block); 0: never */
    uint32_t cut_done;                   /**< the cut of cut_after was made */
    uint32_t stop_ready;                 /**< 1: scen_host returns SCEN_READY when the attempt is READY, before any apply */
} scen;

/** Builds the scenario: the device with the profile and the erase unit, the old image running, the new image of new_size bytes registered, the manifest signed with the RFC 8032 TEST 1 key. 0, or -1. */
int scen_setup(scen *s, uint32_t profile, uint32_t erase_size, uint32_t new_size);
/** Frees the flash. */
void scen_free(scen *s);
/** The part of scen_restart that does not touch the core: the fakes restart and *out is the configuration to make the core with (the memory is mem). */
void scen_prepare(scen *s, uint32_t reason, int first, tpp_updates_config *out);
/** The first start (reason POWER_ON) or a restart for reason (a tpp_updates_reset): the fakes lose their RAM, a new core is made over the same flash and started. 0, or -1. */
int scen_restart(scen *s, uint32_t reason, int first);
/** One poll of the core; the clock moves to the time it asks for when that is in the future. 1 when the core had something to do now. */
int scen_step(scen *s);
/** The updater: does what it must until the attempt ends, the power is cut, or an offer is refused. Restarts the device when the core asks for a restart. */
uint32_t scen_host(scen *s);
/** The invariants of tests.md section 2 that can be read from outside, at a place named where. Counts failures through CHECK. */
void scen_invariants(scen *s, const char *where);
/** The status of the core. */
tpp_updates_status scen_status(scen *s);
/** The version of the running image is the new one (1), the old one (0). */
int scen_running_new(scen *s);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_SCEN_H_ */
