// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/runs.c The twelve scenarios as data and the check of their
 * ends. @ingroup updates_tests */
#include "updates/tests/scen/runs.h"

#include <string.h>

#define D TPP_UPDATES_STATE_DOWNLOADING
const run_def kRuns[] = {
    {"plain update of 16 KiB", 16384u, 0u, 0u, 0u, 0u, 0u, 0u, END_CONFIRMED, 0u, 0u, 0u},
    {"an image of one byte", 1u, 0u, 0u, 0u, 0u, 0u, 0u, END_CONFIRMED, 0u, 0u, 0u},
    {"exactly the erase unit", 0u, 0u, 0u, 0u, 0u, 0u, 0u, END_CONFIRMED, 0u, 0u, 0u},
    {"ends inside a 16-byte unit", 5000u + 7u, 0u, 0u, 0u, 0u, 0u, 0u, END_CONFIRMED, 0u,
     0u, 0u},
    {"not a multiple of the chunk", 3 * 192u + 100u, 0u, 0u, 0u, 0u, 0u, 0u,
     END_CONFIRMED, 0u, 0u, 0u},
    {"a session lost at each fifth chunk", 16384u, 5u, 0u, 0u, 0u, 0u, 0u, END_CONFIRMED,
     0u, 0u, 0u},
    {"rollback by health failure", 4096u, 0u, 0u, 0u, TPP_UPDATES_HEALTH_FAILED, 0u, 0u,
     END_ROLLED_BACK, TPP_UPDATES_REASON_HEALTH_FAILED, 0u, 0u},
    {"rollback by timeout", 4096u, 0u, 0u, 0u, TPP_UPDATES_HEALTH_NOT_YET, 1u, 0u,
     END_ROLLED_BACK, TPP_UPDATES_REASON_CONFIRM_TIMEOUT, 0u, 0u},
    {"rollback by a reset in the trial", 4096u, 0u, 0u, 0u, 0u, 1u, 1u, END_ROLLED_BACK,
     TPP_UPDATES_REASON_TRIAL_RESET, 0u, 0u},
    {"cancel in OFFERED", 4096u, 0u, TPP_UPDATES_STATE_OFFERED, 0u, 0u, 0u, 0u,
     END_FAILED, TPP_UPDATES_REASON_CANCELLED, 0u, 0u},
    {"cancel in DOWNLOADING", 4096u, 0u, D, 0u, 0u, 0u, 0u, END_FAILED,
     TPP_UPDATES_REASON_CANCELLED, 0u, 0u},
    {"cancel in READY", 4096u, 0u, TPP_UPDATES_STATE_READY, 0u, 0u, 0u, 0u, END_FAILED,
     TPP_UPDATES_REASON_CANCELLED, 0u, 0u},
    {"a digest mismatch", 4096u, 0u, 0u, 1u, 0u, 0u, 0u, END_FAILED,
     TPP_UPDATES_REASON_DIGEST_MISMATCH, 0u, 0u},
    {"a mark that fails after it took effect", 4096u, 0u, 0u, 0u, 0u, 0u, 0u, END_FAILED,
     TPP_UPDATES_REASON_BOOT_ERROR, 1u, 0u},
    {"a platform that cannot resume (restart at 0)", 16384u, 0u, 0u, 0u, 0u, 0u, 0u,
     END_CONFIRMED, 0u, 0u, 1u}};
const uint32_t kRunCount = (uint32_t)(sizeof kRuns / sizeof kRuns[0]);

/** Bytes of the image of run r: its size, or the erase unit when that is 0. */
uint32_t run_size(const run_def *r, uint32_t erase) {
    return r->size != 0u ? r->size : erase;
}

/** Sets up s for run r without starting the core; 0, or -1. */
int run_configure(scen *s, const run_def *r, uint32_t profile, uint32_t erase) {
    if (scen_setup(s, profile, erase, run_size(r, erase)) != 0) {
        return -1;
    }
    s->drop_every = r->drop_every, s->cancel_at = r->cancel_at, s->corrupt = r->corrupt,
    s->no_confirm = r->no_confirm, s->reset_in_trial = r->reset_in_trial;
    s->d.h.health = r->health;
    s->d.boot.fail_mark_after = r->mark_fail;
    s->d.slot.no_resume = r->no_resume;
    return 0;
}

/** Sets up s for run r and starts the core for the first time; 0, or -1. */
int run_setup(scen *s, const run_def *r, uint32_t profile, uint32_t erase) {
    return run_configure(s, r, profile, erase) != 0
               ? -1
               : scen_restart(s, TPP_UPDATES_RESET_POWER_ON, 1);
}

/** Checks how run r ended: the state, the reason, the image that runs and the bytes of
 * the slot; cut is 1 when a cut may explain another end. */
void run_check_end(scen *s, const run_def *r, int cut) {
    const tpp_updates_status st = scen_status(s);
    /* a mark that failed after it took effect, and a cut after it: the device cannot know
     * and the new image is tried and confirmed, which is allowed */
    if (r->end == END_CONFIRMED ||
        (cut && r->mark_fail && st.state == TPP_UPDATES_STATE_CONFIRMED)) {
        const uint32_t at =
            fake_boot_region(&s->d.boot, s->d.boot.running) * s->d.region_bytes;
        SCEN_CHECK(st.state == TPP_UPDATES_STATE_CONFIRMED && scen_running_new(s));
        SCEN_CHECK(memcmp(s->d.slots.mem + at, s->new_img, s->new_size) == 0);
        SCEN_CHECK(st.security_floor == 3u);
    } else {
        SCEN_CHECK(!scen_running_new(s));
        SCEN_CHECK(st.state != TPP_UPDATES_STATE_CONFIRMED);
        if (r->end == END_FAILED) {
            SCEN_CHECK(
                st.state == TPP_UPDATES_STATE_FAILED ||
                (cut && r->mark_fail &&
                 st.state == TPP_UPDATES_STATE_ROLLED_BACK)); /* a cut before the mark:
                                                                 NOT_SWITCHED */
        }
        if (r->end == END_ROLLED_BACK) {
            SCEN_CHECK(st.state == TPP_UPDATES_STATE_ROLLED_BACK ||
                       (cut && st.state == TPP_UPDATES_STATE_FAILED));
        }
        if (!cut && r->want != 0u) {
            SCEN_CHECK(st.reason == r->want);
        }
        SCEN_CHECK(st.security_floor == 0u);
    }
}
