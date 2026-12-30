// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/message/messages_rx.c
 * The receive side of the message layer (spec.md sections 5.4 and 7.3): step 8 of the
 * admission (the id, the callee entry of a REQUEST) and the delivery of a complete
 * message by kind, with the final ACK status that the application's own answer gives.
 * @ingroup link_message */
#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/trace_msg.h"

int32_t tpp_link_msg_admit(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h,
                           uint32_t *status) {
    uint32_t entry = 0u;
    if (l == NULL || p == NULL || h == NULL || status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *status = (uint32_t)TPP_LINK_AS_OK;
    if (tpp_link_strm_kind(
            p->kind)) { /* the kinds 4 to 8 are parsed only by a side that streams */
        return tpp_link_strm_admit(l, h, status);
    }
    if (p->kind != (uint8_t)TPP_LINK_KIND_PUBLISH &&
        p->kind != (uint8_t)TPP_LINK_KIND_REQUEST) {
        return TPP_LINK_OK; /* a REPLY and a CANCEL have no step 8 */
    }
    if (!tpp_link_msg_id_usable(l, h->id)) {
        *status = (uint32_t)TPP_LINK_AS_UNKNOWN_ID;
        return TPP_LINK_OK;
    }
    if (p->kind ==
        (uint8_t)TPP_LINK_KIND_REQUEST) { /* call_id already open: MALFORMED; no free
                                             entry: BUSY; else reserved */
        return tpp_link_callee_admit(l, p->channel, h, &entry, status);
    }
    return TPP_LINK_OK;
}

/// The Reserved callee entry of call_id (the one step 8 took); NOT_FOUND when there is
/// none. @param l the link @param call_id the id of the call @return the index of the
/// entry, or NOT_FOUND
static int32_t reserved_entry(const tpp_link *l, uint32_t call_id) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_in *e = tpp_link_in_c(l, i);
        if (e->state == (uint8_t)TPP_LINK_CI_RESERVED && e->call_id == call_id) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

/// A PUBLISH goes to on_message; its result is the final ACK status (spec.md
/// section 7.3). @param l the link @param m the PUBLISH @param status receives the final
/// ACK status @return TPP_LINK_OK
static int32_t deliver_publish(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    tpp_link_message msg;
    int32_t result = TPP_LINK_E_NO_HANDLER;
    memset(&msg, 0, sizeof msg);
    msg.payload = m->payload;
    msg.payload_len = m->payload_len;
    msg.channel = m->channel;
    msg.id = m->head.id;
    msg.acknowledged = m->ackreq;
    TPP_LINK_TR_HDL(l, TPP_LINK_TR_HANDLER_BEGIN, m->channel, TPP_LINK_KIND_PUBLISH,
                    m->head.id, 0u, 0);
    (void)tpp_link_ev_message(l, &msg, &result);
    TPP_LINK_TR_HDL(l, TPP_LINK_TR_HANDLER_END, m->channel, TPP_LINK_KIND_PUBLISH,
                    m->head.id, 0u, result);
    return tpp_link_ev_answer(l, result, status);
}

int32_t tpp_link_msg_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    int32_t entry;
    if (l == NULL || m == NULL || status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *status = (uint32_t)TPP_LINK_AS_OK;
    TPP_LINK_TR_IN(l, m);
    switch (m->head.kind) {
        case TPP_LINK_KIND_PUBLISH:
            return deliver_publish(l, m, status);
        case TPP_LINK_KIND_REQUEST:
            entry = reserved_entry(l, m->head.call_id);
            return entry < 0 ? entry
                             : tpp_link_callee_deliver(l, (uint32_t)entry, m, status);
        case TPP_LINK_KIND_REPLY: /* a REPLY that matches no open call is dropped, and
                                     every REPLY is answered OK so that the replier stops
                                   */
            (void)tpp_link_caller_reply(l, m, status);
            *status = (uint32_t)TPP_LINK_AS_OK;
            return TPP_LINK_OK;
        case TPP_LINK_KIND_CANCEL: /* a valid CANCEL is answered OK, whatever its channel
                                      and whether or not a call is there */
            (void)tpp_link_callee_cancel(l, m->head.call_id);
            return TPP_LINK_OK;
        default:
            if (tpp_link_strm_kind(m->head.kind)) {
                return tpp_link_strm_deliver(l, m, status);
            }
            *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
            return TPP_LINK_OK;
    }
}
