// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/invariants.c The invariants of tests.md section 2 that can be
 * read from outside the core. I1 to I7 and I10 are here; I8 is that the test runs to its
 * end; I9 has its own test. @ingroup updates_tests */
#include <stdio.h>
#include <string.h>

#include "updates/tests/scen/scen.h"

/** Fails the scenario with what went wrong and where. */
static void bad(const char *where, const char *what) {
    scen_fail(__FILE__, __LINE__, what);
    (void)printf("  at %s\n", where);
}

/** True for a state the core can be in. */
static int in_range(uint32_t state) {
    return state >= TPP_UPDATES_STATE_IDLE && state <= TPP_UPDATES_STATE_FAILED;
}

/** Checks the invariants that can be read from outside, counting each failure at the
 * place named where. */
void scen_invariants(scen *s, const char *where) {
    tpp_updates_status st = scen_status(s);
    tpp_updates_boot_info bi;
    memset(&bi, 0, sizeof bi);
    bi.struct_size = (uint32_t)sizeof bi, bi.abi_version = TPP_UPDATES_ABI_VERSION;
    s->d.boot.ops.info(s->d.boot.ops.user, &bi);
    if (!in_range(st.state)) {
        bad(where, "I1 state of states.md section 1");
    }
    if (s->d.boot.bad_boots != 0u) {
        bad(where, "I2 a booted image was not the one registered");
    }
    if (s->d.slots.violations != 0u || s->d.store_flash.violations != 0u) {
        bad(where, "I5 a rule of the flash was broken");
    }
    if (s->floor_seen > st.security_floor) {
        bad(where, "I7 the floor fell");
    }
    if (st.security_floor > s->floor_seen) {
        s->floor_seen = st.security_floor;
    }
    if (s->d.cut.dead) { /* a cut inside the restore: it is not done, so the platform and
                            the journal may differ until the next one */
    } else if (st.state == TPP_UPDATES_STATE_TRIAL && bi.confirmed) {
        bad(where, "I6 TRIAL and the platform says confirmed");
    }
    if (!s->d.cut.dead && bi.trial == TPP_UPDATES_TRIAL_PENDING &&
        st.state != TPP_UPDATES_STATE_SWITCHING) {
        bad(where, "I6 a trial is pending and the journal does not say SWITCHING");
    }
    if (st.state == TPP_UPDATES_STATE_CONFIRMED && !bi.confirmed) {
        bad(where, "I6 CONFIRMED and the platform says unconfirmed");
    }
    if (s->d.boot.reboots > 8u) {
        bad(where, "I10 restarts without end");
    }
    if (!scen_running_new(s) &&
        s->d.boot.phys[bi.running_slot] ==
            0u) { /* I3: the old image runs from region 0: nobody wrote it */
        if (memcmp(s->d.slots.mem, s->old_img, SCEN_OLD_SIZE) != 0) {
            bad(where, "I3 the old slot was written");
        }
    }
    if (st.state >= TPP_UPDATES_STATE_DOWNLOADING &&
        st.state <= TPP_UPDATES_STATE_READY &&
        st.offset <=
            s->new_size) { /* I4: bytes below the durable offset equal the image */
        tpp_updates_record r;
        uint8_t cell[96];
        if (s->d.store.ops.log_read(s->d.store.ops.user, TPP_UPDATES_LOG_JOURNAL, 0u,
                                    cell) == 0 &&
            tpp_updates_record_decode(cell, &r) == TPP_UPDATES_CELL_VALID &&
            !s->corrupt && r.offset != 0u && r.offset <= s->new_size) {
            const uint32_t at =
                fake_boot_region(&s->d.boot, bi.target_slot) * s->d.region_bytes;
            if (memcmp(s->d.slots.mem + at, s->new_img, r.offset) != 0) {
                bad(where, "I4 bytes below the durable offset differ from the image");
            }
        }
    }
}
