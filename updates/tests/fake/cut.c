// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/cut.c The power cut of the fakes; see cut.h. @ingroup updates_tests */
#include "updates/tests/fake/cut.h"

#include <string.h>

#include "tpp/updates/codes.h"

void fake_cut_arm(fake_cut *c, uint32_t at, uint32_t mode, uint32_t variant) {
    memset(c, 0, sizeof *c);
    c->at = at;
    c->mode = mode;
    c->variant = variant;
}

void fake_cut_restart(fake_cut *c) {
    c->dead = 0u;
    c->after_pending = 0u;
}

uint32_t fake_cut_op(fake_cut *c, uint32_t kind) {
    if (c->dead) return FAKE_SKIP;
    c->count++;
    if (c->count < FAKE_CUT_KINDS) c->kinds[c->count] = (uint8_t)kind;
    if (c->at == 0u || c->count != c->at || c->mode == FAKE_CUT_NONE) return FAKE_RUN;
    c->fired = 1u;
    if (c->mode == FAKE_CUT_AFTER) {
        c->after_pending = 1u;
        return FAKE_RUN;
    }
    c->dead = 1u;
    return c->mode == FAKE_CUT_TORN && kind != FAKE_OP_BOOT ? FAKE_TEAR : FAKE_SKIP;
}

int32_t fake_cut_end(fake_cut *c, int32_t rc) {
    if (!c->after_pending) return rc;
    c->after_pending = 0u;
    c->dead = 1u;
    return TPP_UPDATES_E_IO;
}
