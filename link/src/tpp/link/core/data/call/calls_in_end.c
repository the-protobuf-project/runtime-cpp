// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_in_end.c
 * The callee side of a call, part two (spec.md sections 7.3, 7.4, 8.7 and 14.5): the
 * CANCEL of a call being handled, the callee deadline, the end of the REPLY and the
 * session loss.
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_in.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/trace_msg.h"

#if TPP_LINK_CALLS

int32_t tpp_link_callee_cancel(tpp_link *l, uint32_t call_id) {
    uint32_t i;
    if (l == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_in *e = tpp_link_in(l, i);
        if (e->state == (uint8_t)TPP_LINK_CI_HANDLING &&
            (uint32_t)e->call_id == call_id) {
            const uint32_t channel = e->channel;
            const int freed =
                tpp_link_strm_i_stop(l, i); /* its RITEMs and GRANT that have no packet
                                               taken are dropped (spec.md section 7.7) */
            memset(e, 0, sizeof *e); /* freed first: the handler may call reply, which
                                        then finds no call */
            TPP_LINK_TR_SERVED(l, channel, call_id, TPP_LINK_STATUS_CANCELLED);
            (void)tpp_link_ev_raise(l, (uint32_t)TPP_LINK_EV_CALL_CANCELLED,
                                    (int32_t)call_id);
            if (freed != 0) {
                tpp_link_strm_flush(
                    l); /* the position is free: what waits for it goes, then CAN_SEND */
                (void)tpp_link_chtx_notify(l, channel);
            }
            break;
        }
    }
    return TPP_LINK_OK; /* Replying, Reserved or unknown: no effect, and the CANCEL is
                           answered OK */
}

int32_t tpp_link_callee_replied(tpp_link *l, const tpp_link_tx_done *d) {
    uint32_t i;
    if (l == NULL || d == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_in *e = tpp_link_in(l, i);
        if (e->state == (uint8_t)TPP_LINK_CI_REPLYING && e->call_id == d->call_id) {
            memset(e, 0, sizeof *e); /* any final status; BUSY only after its 9th send,
                                        chan_tx resends the rest */
            return TPP_LINK_OK;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_callee_expire(tpp_link *l) {
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_in *e = tpp_link_in(l, i);
        if (e->state == (uint8_t)TPP_LINK_CI_HANDLING &&
            tpp_link_time_due(tpp_link_now(l), e->deadline)) {
            const uint32_t call_id = e->call_id;
            const uint32_t channel = e->channel;
            const int freed = tpp_link_strm_i_stop(l, i);
            memset(e, 0, sizeof *e);
            tpp_link_cnt_inc(
                l, TPP_LINK_C_CALLS_EXPIRED); /* a Replying call has no timer: its expiry
                                                 does nothing and is not counted */
            TPP_LINK_TR_SERVED(l, channel, call_id, TPP_LINK_STATUS_DEADLINE_EXCEEDED);
            (void)tpp_link_ev_raise(l, (uint32_t)TPP_LINK_EV_CALL_EXPIRED,
                                    (int32_t)call_id);
            if (freed != 0) {
                tpp_link_strm_flush(l);
                (void)tpp_link_chtx_notify(l, channel);
            }
            rc = TPP_LINK_OK;
        }
    }
    return rc;
}

int32_t tpp_link_callee_deadline(const tpp_link *l, uint32_t *when) {
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    uint32_t i;
    if (l == NULL || when == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_in *e = tpp_link_in_c(l, i);
        if (e->state == (uint8_t)TPP_LINK_CI_HANDLING &&
            (rc != TPP_LINK_OK || (uint32_t)(*when - e->deadline) - 1u < 0x7FFFFFFFu)) {
            *when = e->deadline;
            rc = TPP_LINK_OK;
        }
    }
    return rc;
}

int32_t tpp_link_callee_clear(tpp_link *l) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        TPP_LINK_TR_LOSS(l, tpp_link_in_c(l, i));
        memset(tpp_link_in(l, i), 0, sizeof(tpp_link_call_in));
    }
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_CALLS */
