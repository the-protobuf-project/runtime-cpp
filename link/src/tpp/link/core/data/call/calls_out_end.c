// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_out_end.c
 * The caller side of a call, part two: how a call ends without a REPLY (spec.md
 * sections 7.4, 7.5 and 8.7): cancel, the deadline, the CANCEL that follows the REQUEST,
 * and the session loss.
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_out.h"

#include "tpp/link/core/data/call/calls_out_int.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/data/stream/strm.h"

#if TPP_LINK_CALLS

int32_t tpp_link_caller_cancel(tpp_link *l, uint32_t call_id) {
    int32_t i;
    uint8_t st;
    if (l == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    i = tpp_link_co_find(l, call_id);
    if (i < 0) {
        return TPP_LINK_E_NOT_FOUND;
    }
    st = tpp_link_out_c(l, (uint32_t)i)->state;
    if (st == (uint8_t)TPP_LINK_CO_CANCELLING) {
        return TPP_LINK_OK; /* already cancelled: no effect */
    }
    if (st != (uint8_t)TPP_LINK_CO_ISSUED && st != (uint8_t)TPP_LINK_CO_WAITING) {
        return TPP_LINK_E_NOT_FOUND; /* Replied: the call is complete */
    }
    tpp_link_co_stop(l, (uint32_t)i, (uint32_t)TPP_LINK_STATUS_CANCELLED);
    return TPP_LINK_OK;
}

/// A call in Replied or Cancelling whose REQUEST is queued again after a BUSY is not sent
/// again: the REQUEST is dropped and the entry freed. @param l the link @param i the
/// index of the entry
static void settle(tpp_link *l, uint32_t i) {
    const uint32_t slot = tpp_link_co_droppable(l, i);
    const uint8_t st = tpp_link_out_c(l, i)->state;
    const uint32_t channel = tpp_link_out_c(l, i)->channel;
    if (slot != 0u &&
        (st == (uint8_t)TPP_LINK_CO_REPLIED || st == (uint8_t)TPP_LINK_CO_CANCELLING) &&
        tpp_link_chtx_drop(l, slot) == TPP_LINK_OK) {
        tpp_link_co_free(l, i);
        (void)tpp_link_caller_flush(l); /* the position of the channel is free: a CANCEL
                                           that waited for it goes first */
        (void)tpp_link_chtx_notify(l, channel);
    }
}

int32_t tpp_link_caller_settle(tpp_link *l) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        settle(l, i);
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_expire(tpp_link *l) {
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *e = tpp_link_out_c(l, i);
        if ((e->state == (uint8_t)TPP_LINK_CO_ISSUED ||
             e->state == (uint8_t)TPP_LINK_CO_WAITING) &&
            tpp_link_time_due(tpp_link_now(l), e->deadline)) {
            tpp_link_cnt_inc(
                l, TPP_LINK_C_CALLS_EXPIRED); /* not counted in Replied or Cancelling:
                                                 those have no timer */
            tpp_link_co_stop(l, i, (uint32_t)TPP_LINK_STATUS_DEADLINE_EXCEEDED);
            rc = TPP_LINK_OK;
        } else {
            settle(l, i);
        }
    }
    return rc;
}

int32_t tpp_link_caller_flush(tpp_link *l) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_out *e = tpp_link_out(l, i);
        if (e->state == (uint8_t)TPP_LINK_CO_CANCELLING &&
            (e->spare[1] & (uint8_t)TPP_LINK_COF_REQ_DONE) != 0u &&
            (e->spare[1] & (uint8_t)TPP_LINK_COF_CANCEL_QUEUED) == 0u &&
            tpp_link_chtx_queue_cancel(l, e->channel, i) == TPP_LINK_OK) {
            e->spare[1] =
                (uint8_t)(e->spare[1] |
                          (uint8_t)
                              TPP_LINK_COF_CANCEL_QUEUED); /* it has the channel's
                                                              in-flight position now */
        }
    }
    tpp_link_strm_flush(l); /* then the grants and the ENDs that wait for a position
                               (spec.md section 5.5) */
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_clear(tpp_link *l) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_out *e = tpp_link_out(l, i);
        if (e->state == (uint8_t)TPP_LINK_CO_ISSUED ||
            e->state == (uint8_t)TPP_LINK_CO_WAITING) {
            e->state =
                (uint8_t)TPP_LINK_CO_FAILED; /* kept taken until its completion ran, so
                                                that no callback can issue a call */
        } else {
            tpp_link_co_free(l, i); /* Replied and Cancelling are not visible to the
                                       application: nothing is reported */
        }
    }
    l->session.next_call_id =
        0u; /* the counter starts at 1 in every session (spec.md section 7.4) */
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_fail(tpp_link *l) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_co_cb cb;
        if (tpp_link_out_c(l, i)->state == (uint8_t)TPP_LINK_CO_FAILED) {
            tpp_link_co_take(l, i, &cb);
            tpp_link_co_fire(l, &cb, (uint32_t)TPP_LINK_STATUS_UNAVAILABLE, NULL, 0u);
            tpp_link_co_free(l, i);
        }
    }
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_CALLS */
