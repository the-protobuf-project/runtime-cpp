// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/message/messages.c
 * The send side of the message layer (spec.md sections 6.7, 7.3 and 7.5): the final ACK
 * status to a call status, the checks and the queueing of a publish, the completion of an
 * acknowledged publish, and its failure when the session is lost. The receive side
 * (admission and delivery) is in messages_rx.c.
 * @ingroup link_message */
#include "tpp/link/core/data/message/messages.h"

#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/trace_msg.h"

int32_t tpp_link_msg_status(uint32_t ack_status, uint32_t *rpc) {
    uint32_t s;
    if (rpc == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    switch (ack_status) {
        case TPP_LINK_AS_OK:
            s = 0u;
            break;
        case TPP_LINK_AS_BUSY:
            s = (uint32_t)TPP_LINK_STATUS_RESOURCE_EXHAUSTED;
            break;
        case TPP_LINK_AS_TOO_LARGE:
        case TPP_LINK_AS_MALFORMED:
            s = (uint32_t)TPP_LINK_STATUS_INVALID_ARGUMENT;
            break;
        case TPP_LINK_AS_NOT_OPEN:
            s = (uint32_t)TPP_LINK_STATUS_FAILED_PRECONDITION;
            break;
        case TPP_LINK_AS_UNKNOWN_ID:
        case TPP_LINK_AS_NO_HANDLER:
        case TPP_LINK_AS_UNSUPPORTED:
            s = (uint32_t)TPP_LINK_STATUS_UNIMPLEMENTED;
            break;
        default:
            s = (uint32_t)TPP_LINK_STATUS_INTERNAL;
            break; /* 8..15 are reserved: spec.md 7.5 maps 8 (AUTH) to UNAUTHENTICATED,
                      calls.linkvec still INTERNAL */
    }
    *rpc = s;
    return ack_status > 15u ? TPP_LINK_E_INVALID_ARGUMENT
                            : TPP_LINK_OK; /* a final ACK status is a nibble */
}

int32_t tpp_link_msg_publish(tpp_link *l, const tpp_link_publish_args *a) {
    tpp_link_tx_req r;
    uint32_t slot = 0u;
    int32_t rc =
        tpp_link_msg_check(l, a->id, a->payload_len); /* NOT_OPEN, UNKNOWN_ID, TOO_LARGE,
                                                         NO_CODEC (spec.md section 6.7) */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    memset(&r, 0, sizeof r);
    r.payload = a->payload;
    r.payload_len = a->payload_len;
    r.id = (uint16_t)a->id; /* at most 12287: the agreed names */
    r.channel = (uint8_t)a->channel;
    r.kind = (uint8_t)TPP_LINK_KIND_PUBLISH;
    r.ackreq = (uint8_t)((a->flags & (uint32_t)TPP_LINK_PUB_ACK) != 0u ? 1u : 0u);
    if (r.ackreq != 0u) { /* only an acknowledged publish has a result */
        r.user = a->user;
        r.on_result = a->on_result;
    }
    return tpp_link_chtx_queue(
        l, &r, &slot); /* WOULD_BLOCK is counted there and sets the CAN_SEND flag */
}

int32_t tpp_link_msg_tx_done(tpp_link *l, const tpp_link_tx_done *d) {
    uint32_t rpc = 0u;
    int32_t rc = TPP_LINK_OK;
    if (d == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    TPP_LINK_TR_DONE(l, d);
    switch (d->kind) {
        case TPP_LINK_KIND_PUBLISH:
            if (d->ackreq != 0u) { /* CAN_SEND follows from the report (report.c): the
                                      completion comes first */
                (void)tpp_link_msg_status(d->status, &rpc);
                (void)tpp_link_ev_result(l, d->on_result, d->user, 0u, rpc, NULL, 0u);
            }
            break;
        case TPP_LINK_KIND_REQUEST:
        case TPP_LINK_KIND_CANCEL:
            rc = tpp_link_caller_acked(l, d);
            break;
        case TPP_LINK_KIND_REPLY:
            rc = tpp_link_callee_replied(l, d);
            break;
        default: /* ITEM, END, RITEM, GRANT and RGRANT (spec.md section 7.7); an error
                    with streaming built out */
            rc = tpp_link_strm_kind(d->kind) ? tpp_link_strm_tx_done(l, d)
                                             : TPP_LINK_E_INVALID_ARGUMENT;
            if (rc != TPP_LINK_OK) {
                return rc;
            }
            break;
    }
    (void)tpp_link_caller_flush(l); /* the channel may be free for the CANCEL of a call
                                       that waited for it (spec.md section 7.4) */
    return rc;
}

int32_t tpp_link_msg_fail_all(tpp_link *l) {
    uint32_t i;
    for (i = 1u; i <= (uint32_t)l->kept.tx_slots; i++) {
        tpp_link_tx_slot *s = tpp_link_txs(l, i);
        if (s->state == (uint8_t)TPP_LINK_TS_FAILED) { /* kept by tpp_link_chtx_clear */
            const tpp_link_tx_slot t = *s;
            memset(s, 0,
                   sizeof *s); /* freed first: the callback may call back into the link */
            TPP_LINK_TR_LOST(l, &t);
            (void)tpp_link_ev_result(l, t.on_result, t.user, 0u,
                                     (uint32_t)TPP_LINK_STATUS_UNAVAILABLE, NULL, 0u);
        }
    }
    return TPP_LINK_OK;
}
