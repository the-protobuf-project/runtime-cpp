// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/run.c The update procedure: tracking.md section 4 as a loop. Each
 * pass reads the device and does the one step that its state asks for; a step whose
 * answer was lost is done again. @ingroup updates_host */
#include <string.h>

#include "runp.h"

/** Asks the device for its update status; a failed call records the error. @param c the
 * run @param st where the status goes @return 0, or the error of the call */
static int32_t status_of(run_ctx *c, tpp_updates_status *st) {
    int32_t rc;
    rc = tpp_updates_host_inspect(c->h, 0u, st);
    if (rc != 0) {
        run_error(c, TPP_UPDATES_CALL_INSPECT, rc);
    }
    return rc;
}

/** The offer step: offers the signed manifest; a device that is busy or low on battery is
 * asked again later, for at most 10 minutes. @param c the run */
static void offer_step(run_ctx *c) {
    tpp_updates_reply rp;
    int32_t rc;
    rc = tpp_updates_host_offer(c->h, c->cfg->attempt_id, c->cfg->body, c->cfg->key_id,
                                c->cfg->signature, c->cfg->preferred_chunk, &rp);
    if (rc != 0) {
        return run_error(c, TPP_UPDATES_CALL_OFFER, rc);
    }
    if (rp.decision == TPP_UPDATES_DECISION_REFUSED) {
        if ((rp.reason == TPP_UPDATES_REASON_BUSY ||
             rp.reason == TPP_UPDATES_REASON_BATTERY_LOW) &&
            c->h->now - c->t0 <
                600000u) { /* not now: the device says when to ask again */
            (void)run_pause(c, rp.retry_after_s != 0u && rp.retry_after_s < 30u
                                   ? rp.retry_after_s * 1000u
                                   : 2000u);
            return;
        }
        return run_end(c, TPP_UPDATES_OUTCOME_REFUSED, rp.reason);
    }
    c->chunk = rp.chunk_size != 0u ? rp.chunk_size : c->chunk;
    if (c->rec->offered_ms == 0u) {
        c->rec->offered_ms = run_time(c);
    }
    c->rec->state = rp.state, c->rec->offset = rp.offset;
    run_emit(c);
}

/** The latest attempt of the device is not this run's: its history says what became of
 * ours (tracking.md section 4), or that it is lost. @param c the run */
static void lost_step(run_ctx *c) {
    tpp_updates_record h[8];
    uint32_t n = 0u;
    int32_t rc;
    rc = tpp_updates_host_history(c->h, 8u, h, 8u, &n);
    if (rc != 0) {
        return run_error(c, TPP_UPDATES_CALL_HISTORY, rc);
    }
    for (uint32_t i = 0u; i < n; i++) {
        if (h[i].attempt_id != c->cfg->attempt_id) {
            continue;
        }
        c->rec->state = h[i].state, c->rec->reason = h[i].reason;
        return run_end(c,
                       h[i].state == TPP_UPDATES_STATE_CONFIRMED
                           ? TPP_UPDATES_OUTCOME_CONFIRMED
                       : h[i].state == TPP_UPDATES_STATE_ROLLED_BACK
                           ? TPP_UPDATES_OUTCOME_ROLLED_BACK
                           : TPP_UPDATES_OUTCOME_FAILED,
                       h[i].reason);
    }
    run_end(c, TPP_UPDATES_OUTCOME_UNKNOWN, 0u);
}

/** The apply step: asks the device to install the image it holds; busy or low on battery
 * means ask again in 2 s. @param c the run */
static void apply_step(run_ctx *c) {
    tpp_updates_reply rp;
    int32_t rc;
    rc = tpp_updates_host_apply(c->h, c->cfg->attempt_id, 0u, &rp);
    if (rc != 0) {
        return run_error(c, TPP_UPDATES_CALL_APPLY, rc);
    }
    if (rp.decision == TPP_UPDATES_DECISION_REFUSED) {
        if (rp.reason == TPP_UPDATES_REASON_BUSY ||
            rp.reason == TPP_UPDATES_REASON_BATTERY_LOW) {
            return (void)run_pause(c, 2000u);
        }
        return run_end(c, TPP_UPDATES_OUTCOME_FAILED, rp.reason);
    }
    /* ACCEPTED and ALREADY_ACCEPTED both leave the state READY while the device reads the
       slot back in its polls: the outcome comes from the status (tracking.md section 4),
       which the loop reads after this pause; a repeat of the call on the next pass is
       what finds a device that restarted and lost the read-back. */
    if (c->rec->applied_ms == 0u) {
        c->rec->applied_ms = run_time(c), run_emit(c);
    }
    (void)run_pause(c, c->cfg->poll_ms != 0u ? c->cfg->poll_ms / 5u : 100u);
}

/** The trial step: waits, confirms or reverts the trial, as the run was told to
 * (in_trial). @param c the run */
static void trial_step(run_ctx *c) {
    uint32_t state = 0u;
    int32_t rc;
    if (c->cfg->in_trial == TPP_UPDATES_IN_TRIAL_WAIT) {
        return run_end(c, TPP_UPDATES_OUTCOME_TRIAL, 0u);
    }
    if (c->cfg->in_trial == TPP_UPDATES_IN_TRIAL_REVERT) {
        rc = tpp_updates_host_revert(c->h, c->cfg->attempt_id, &state);
    } else {
        rc = tpp_updates_host_confirm(c->h, c->cfg->attempt_id, &state);
    }
    if (rc != 0) {
        run_error(c,
                  c->cfg->in_trial == TPP_UPDATES_IN_TRIAL_REVERT
                      ? TPP_UPDATES_CALL_REVERT
                      : TPP_UPDATES_CALL_CONFIRM,
                  rc);
    }
}

/** Counts a segment that sent a chunk and gained no byte (the device's offset after it is
 * what the status says now). @param c the run @param st the status read after the segment
 * @return 1 after 3 such segments in a row, else 0 */
static int stalled(run_ctx *c, const tpp_updates_status *st) {
    if (c->seg_sent != 0u) {
        c->stalled = st->offset > c->seg_start ? 0u : c->stalled + 1u;
    }
    c->seg_sent = 0u;
    return c->stalled >= 3u;
}

/** One round of a run that is going: what to do next for the state the device reported.
 * @param c the run @param st the status */
static void active(run_ctx *c, const tpp_updates_status *st) {
    switch (st->state) {
        case TPP_UPDATES_STATE_OFFERED:
        case TPP_UPDATES_STATE_DOWNLOADING:
            if (stalled(c, st)) {
                return run_end(c, TPP_UPDATES_OUTCOME_STALLED, 0u);
            }
            run_segment(c, st->offset);
            (void)run_pause(c, c->cfg->poll_ms != 0u
                                   ? c->cfg->poll_ms / 5u
                                   : 100u); /* a moment for the writes that are staged */
            break;
        case TPP_UPDATES_STATE_READY:
            if (!c->cfg->apply) {
                return run_end(c, TPP_UPDATES_OUTCOME_READY, 0u);
            }
            apply_step(c);
            break;
        default:
            if (st->state == TPP_UPDATES_STATE_TRIAL) {
                trial_step(c);
            }
            (void)run_pause(c, c->cfg->poll_ms != 0u
                                   ? c->cfg->poll_ms
                                   : 500u); /* the trial also waits for the next look */
    }
}

int32_t tpp_updates_host_run(tpp_updates_host *h, const tpp_updates_run *cfg,
                             tpp_updates_attempt *rec) {
    run_ctx c;
    if (h == NULL || cfg == NULL || rec == NULL || !h->used ||
        cfg->struct_size < sizeof *cfg || cfg->attempt_id == 0u || cfg->body == NULL ||
        cfg->signature == NULL || cfg->image.read == NULL || cfg->image.size == 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&c, 0, sizeof c);
    memset(rec, 0, sizeof *rec);
    c.calls0 = h->notes.calls, c.h = h, c.cfg = cfg, c.rec = rec, c.t0 = h->now,
    c.chunk = cfg->preferred_chunk != 0u ? cfg->preferred_chunk : 192u;
    rec->attempt_id = cfg->attempt_id, rec->release_id = cfg->release_id,
    rec->size = cfg->image.size, rec->planned_ms = run_time(&c);
    run_emit(&c);
    while (rec->outcome == TPP_UPDATES_OUTCOME_NONE) {
        tpp_updates_status st;
        if (h->now - c.t0 > (cfg->total_ms != 0u ? cfg->total_ms : 3600000u)) {
            run_end(&c, TPP_UPDATES_OUTCOME_UNREACHABLE, 0u);
            break;
        }
        if (!run_open(&c)) {
            break;
        }
        memset(&st, 0, sizeof st);
        if (status_of(&c, &st) != 0) {
            if (++c.fails > 200u) {
                run_end(&c, TPP_UPDATES_OUTCOME_UNREACHABLE, 0u);
            } else {
                (void)run_pause(&c, 250u);
            }
            continue;
        }
        c.fails = 0u;
        if (st.attempt_id != cfg->attempt_id) { /* the latest attempt is another one */
            if (st.state != TPP_UPDATES_STATE_IDLE &&
                st.state < TPP_UPDATES_STATE_CONFIRMED) {
                run_end(&c, TPP_UPDATES_OUTCOME_FOREIGN, st.attempt_id);
            } else if (rec->offered_ms != 0u) {
                lost_step(&c);
            } else {
                offer_step(&c);
            }
            continue;
        }
        (void)run_read(&c, &st);
        if (st.state == TPP_UPDATES_STATE_CONFIRMED) {
            run_end(&c, TPP_UPDATES_OUTCOME_CONFIRMED, st.reason);
        } else if (st.state == TPP_UPDATES_STATE_ROLLED_BACK) {
            run_end(&c, TPP_UPDATES_OUTCOME_ROLLED_BACK, st.reason);
        } else if (st.state == TPP_UPDATES_STATE_FAILED) {
            run_end(&c,
                    st.reason == TPP_UPDATES_REASON_CANCELLED
                        ? TPP_UPDATES_OUTCOME_CANCELLED
                        : TPP_UPDATES_OUTCOME_FAILED,
                    st.reason);
        } else {
            active(&c, &st);
        }
    }
    return TPP_UPDATES_OK;
}
