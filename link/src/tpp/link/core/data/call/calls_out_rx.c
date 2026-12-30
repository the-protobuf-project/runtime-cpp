// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_out_rx.c
 * The caller side of a call, part three: what arrives for an issued call: a REPLY
 * (spec.md section 7.3) and the final ACK of its REQUEST or CANCEL (section 14.4, the
 * table of events), with the mapping of a refusal to a call status (section 7.5).
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_out.h"

#include "tpp/link/core/data/call/calls_out_int.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/data/stream/strm.h"

#if TPP_LINK_CALLS

int32_t tpp_link_caller_reply(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    int32_t i;
    tpp_link_call_out *e;
    tpp_link_co_cb cb;
    uint32_t channel;
    const uint32_t st = m != NULL && m->head.status <= 16u
                            ? (uint32_t)m->head.status
                            : (uint32_t)TPP_LINK_STATUS_UNKNOWN; /* 17..255: reserved */
    if (l == NULL || m == NULL || status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *status = (uint32_t)
        TPP_LINK_AS_OK; /* every REPLY is answered OK, whether or not a call is there */
    i = tpp_link_co_find(l, m->head.call_id);
    if (i < 0) {
        return TPP_LINK_OK;
    }
    e = tpp_link_out(l, (uint32_t)i);
    channel = e->channel;
    if (e->state ==
        (uint8_t)TPP_LINK_CO_ISSUED) { /* the REQUEST is still in flight: complete, and
                                          wait for its ACK invisibly */
        tpp_link_co_take(l, (uint32_t)i, &cb);
        e->state = (uint8_t)TPP_LINK_CO_REPLIED;
        tpp_link_co_fire(l, &cb, st, m->payload, m->payload_len);
    } else if (e->state == (uint8_t)TPP_LINK_CO_WAITING) {
        const int in_flight = tpp_link_strm_o_stop(
            l, (uint32_t)i); /* what has no packet taken is dropped; a message in flight
                                keeps the entry as Replied */
        tpp_link_co_take(l, (uint32_t)i, &cb);
        if (in_flight != 0) {
            e->state = (uint8_t)TPP_LINK_CO_REPLIED;
        } else {
            tpp_link_co_free(l, (uint32_t)i);
        }
        tpp_link_co_fire(l, &cb, st, m->payload, m->payload_len);
        if (in_flight == 0) {
            (void)tpp_link_chtx_notify(l, channel); /* the completion first */
        }
    } /* Replied, Cancelling, or a call being failed: dropped */
    return TPP_LINK_OK;
}

/// The REQUEST of entry i ended with final ACK status: the rows of the table of spec.md
/// section 14.4. @param l the link @param i the index of the entry @param status the
/// final ACK status
static void request_ended(tpp_link *l, uint32_t i, uint32_t status) {
    tpp_link_call_out *e = tpp_link_out(l, i);
    tpp_link_co_cb cb;
    uint32_t rpc = 0u;
    e->spare[0] = 0u; /* the REQUEST has no transmit slot any more */
    if (e->state == (uint8_t)TPP_LINK_CO_ISSUED && status == (uint32_t)TPP_LINK_AS_OK) {
        e->state = (uint8_t)TPP_LINK_CO_WAITING;
    } else if (e->state == (uint8_t)TPP_LINK_CO_ISSUED) { /* refused: the status of
                                                             section 7.5, no CANCEL */
        tpp_link_co_take(l, i, &cb);
        tpp_link_co_free(l, i);
        (void)tpp_link_msg_status(status, &rpc);
        tpp_link_co_fire(l, &cb, rpc, NULL, 0u);
    } else if (e->state == (uint8_t)TPP_LINK_CO_CANCELLING &&
               status == (uint32_t)TPP_LINK_AS_OK) {
        e->spare[1] =
            (uint8_t)(e->spare[1] |
                      (uint8_t)TPP_LINK_COF_REQ_DONE); /* now the CANCEL may go */
        (void)tpp_link_caller_flush(l);
    } else if (e->state == (uint8_t)TPP_LINK_CO_REPLIED ||
               e->state == (uint8_t)TPP_LINK_CO_CANCELLING) {
        tpp_link_co_free(l, i); /* Replied: any status; Cancelling: not OK, no CANCEL */
    }
}

int32_t tpp_link_caller_acked(tpp_link *l, const tpp_link_tx_done *d) {
    const tpp_link_call_out *e;
    if (l == NULL || d == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (d->call_index >= l->kept.max_calls) {
        return TPP_LINK_E_NOT_FOUND;
    }
    e = tpp_link_out_c(l, d->call_index);
    if (e->state == (uint8_t)TPP_LINK_CO_FREE ||
        e->state == (uint8_t)TPP_LINK_CO_FAILED ||
        (uint32_t)e->call_id != (uint32_t)d->call_id) {
        return TPP_LINK_E_NOT_FOUND;
    }
    if (d->kind == (uint8_t)TPP_LINK_KIND_CANCEL) {
        if (e->state == (uint8_t)TPP_LINK_CO_CANCELLING) {
            tpp_link_co_free(l, d->call_index); /* any status but BUSY; the 9th BUSY frees
                                                   it too (spec.md section 6.6) */
        }
    } else if (d->kind == (uint8_t)TPP_LINK_KIND_REQUEST) {
        request_ended(l, d->call_index, d->status);
    }
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_CALLS */
