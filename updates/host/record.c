// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/record.c The record of an attempt: its time stamps, the sink, the
 * link errors, the waits of the run. @ingroup updates_host */
#include <string.h>

#include "runp.h"

uint64_t run_time(const run_ctx *c) {
    return c->cfg->wall_ms != NULL ? c->cfg->wall_ms(c->h->io.user) : c->h->now;
}

void run_emit(run_ctx *c) {
    c->rec->last_event_ms = run_time(c), c->rec->calls = c->h->notes.calls - c->calls0;
    if (c->cfg->sink != NULL) {
        c->cfg->sink(c->cfg->sink_user, c->rec);
    }
}

void run_error(run_ctx *c, uint32_t call, int32_t status) {
    tpp_updates_attempt *r = c->rec;
    tpp_updates_link_error e = {call, status, run_time(c)};
    if (r->error_count < TPP_UPDATES_RECORD_ERRORS) {
        r->errors[r->error_count] = e;
    } else {
        memmove(&r->errors[0], &r->errors[1],
                (TPP_UPDATES_RECORD_ERRORS - 1u) * sizeof r->errors[0]);
        r->errors[TPP_UPDATES_RECORD_ERRORS - 1u] = e;
    }
    r->error_count++;
    run_emit(c);
}

void run_end(run_ctx *c, uint32_t outcome, uint32_t reason) {
    c->rec->outcome = outcome, c->rec->outcome_reason = reason,
    c->rec->ended_ms = run_time(c);
    run_emit(c);
}

int32_t run_pause(run_ctx *c, uint32_t ms) {
    const uint64_t end = c->h->now + ms;
    while (c->h->now < end) {
        const int32_t rc = c->h->io.step(c->h->io.user, &c->h->now);
        if (rc != TPP_UPDATES_OK) {
            return rc;
        }
    }
    return TPP_UPDATES_OK;
}

int run_open(run_ctx *c) {
    const uint64_t end =
        c->h->now + (c->cfg->connect_ms != 0u ? c->cfg->connect_ms : 60000u);
    while (tpp_link_get_state(c->h->link) != TPP_LINK_STATE_OPEN) {
        if (c->h->now > end ||
            c->h->now - c->t0 > (c->cfg->total_ms != 0u ? c->cfg->total_ms : 3600000u) ||
            c->h->io.step(c->h->io.user, &c->h->now) != TPP_UPDATES_OK) {
            run_end(c, TPP_UPDATES_OUTCOME_UNREACHABLE, 0u);
            return 0;
        }
    }
    return 1;
}

int run_read(run_ctx *c, const tpp_updates_status *st) {
    tpp_updates_attempt *r = c->rec;
    const int changed = r->state != st->state || r->reason != st->reason;
    r->state = st->state, r->reason = st->reason, r->offset = st->offset,
    r->running = st->running;
    if (st->attempt_id == r->attempt_id) {
        r->size = st->size, r->to_version = st->to_version,
        r->from_version = st->from_version;
    }
    if (changed) {
        const uint64_t t = run_time(c);
        if (st->state == TPP_UPDATES_STATE_READY && r->verified_ms == 0u) {
            r->verified_ms = t;
        }
        if (st->state == TPP_UPDATES_STATE_TRIAL && r->trial_ms == 0u) {
            r->trial_ms = t;
        }
        run_emit(c);
    }
    return changed;
}
