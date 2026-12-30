// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_rx.c
 * Streaming calls, part three: what arrives. Admission (spec.md section 5.4 step 8) of
 * the kinds ITEM, END, RITEM, GRANT and RGRANT, and their delivery (section 7.3): an item
 * goes to the item handler of its direction, an END is the event REQUEST_END, a grant
 * raises a limit.
 * @ingroup link_stream */
#include "tpp/link/core/data/stream/strm_int.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/trace_msg.h"

#if TPP_LINK_STREAMING

/// The counters of the call of the message of kind: its entry in the table the kind is
/// looked up in (the receiver's table); NULL when the call is not open. @param l the link
/// @param kind the kind of the message @param call_id the id of the call @param index
/// receives the index of the entry, or a negative error code @param channel receives the
/// channel of the call @return the counters, or NULL
static tpp_link_stream *entry_of(tpp_link *l, uint32_t kind, uint32_t call_id,
                                 int32_t *index, uint32_t *channel) {
    int32_t i = tpp_link_strm_by_caller(kind) ? tpp_link_strm_find_i(l, call_id)
                                              : tpp_link_strm_find_o(l, call_id);
    *index = i;
    if (i < 0) {
        return NULL;
    }
    if (tpp_link_strm_by_caller(kind)) {
        *channel = tpp_link_in_c(l, (uint32_t)i)->channel;
        return &tpp_link_in(l, (uint32_t)i)->st;
    }
    *channel = tpp_link_out_c(l, (uint32_t)i)->channel;
    return &tpp_link_out(l, (uint32_t)i)->st;
}

int32_t tpp_link_strm_admit(tpp_link *l, const tpp_link_msg_head *h, uint32_t *status) {
    int32_t i;
    uint32_t ch = 0u;
    const uint32_t kind = h->kind;
    const tpp_link_stream *s = entry_of(l, kind, h->call_id, &i, &ch);
    *status = (uint32_t)TPP_LINK_AS_OK;
    if (s == NULL) { /* no open call: the normal race of a call that ended (spec.md
                        section 5.4 step 8) */
        *status = (uint32_t)TPP_LINK_AS_ENDED;
    } else if (((kind == (uint32_t)TPP_LINK_KIND_ITEM ||
                 kind == (uint32_t)TPP_LINK_KIND_END) &&
                (s->flags & (uint8_t)TPP_LINK_STF_END) != 0u) ||
               ((kind == (uint32_t)TPP_LINK_KIND_ITEM ||
                 kind == (uint32_t)TPP_LINK_KIND_RITEM) &&
                s->received == s->granted)) {
        *status = (uint32_t)TPP_LINK_AS_MALFORMED; /* after the END, a second END, or
                                                      outside the window (rule 6) */
    }
    return TPP_LINK_OK;
}

/// An item to the handler of its direction; the result is the final status, and an OK
/// counts the item as received (rule 2 of spec.md section 7.7). @param l the link
/// @param m the ITEM or RITEM @param status receives the final ACK status (left alone
/// when the call is not open)
static void item(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    const uint32_t kind = m->head.kind;
    int32_t i, result = TPP_LINK_E_NO_HANDLER;
    uint32_t ch = 0u;
    tpp_link_item it;
    tpp_link_stream *s = entry_of(l, kind, m->head.call_id, &i, &ch);
    if (s == NULL) {
        return;
    }
    memset(&it, 0, sizeof it);
    it.payload = m->payload;
    it.payload_len = m->payload_len;
    it.channel = m->channel;
    it.call_id = m->head.call_id;
    TPP_LINK_TR_HDL(l, TPP_LINK_TR_HANDLER_BEGIN, m->channel, kind, 0u, m->head.call_id,
                    0);
    (void)tpp_link_ev_item(l, kind == (uint32_t)TPP_LINK_KIND_ITEM, &it, &result);
    TPP_LINK_TR_HDL(l, TPP_LINK_TR_HANDLER_END, m->channel, kind, 0u, m->head.call_id,
                    result);
    (void)tpp_link_ev_answer(l, result, status);
    s = entry_of(l, kind, m->head.call_id, &i,
                 &ch); /* the handler may have ended the call */
    if (s != NULL && *status == (uint32_t)TPP_LINK_AS_OK) {
        s->received = (uint8_t)(s->received + 1u);
    }
}

int32_t tpp_link_strm_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    const uint32_t kind = m->head.kind;
    int32_t i;
    uint32_t ch = 0u;
    tpp_link_stream *s;
    *status = (uint32_t)TPP_LINK_AS_OK;
    if (kind == (uint32_t)TPP_LINK_KIND_ITEM || kind == (uint32_t)TPP_LINK_KIND_RITEM) {
        item(l, m, status);
        return TPP_LINK_OK;
    }
    s = entry_of(l, kind, m->head.call_id, &i, &ch);
    if (s == NULL) { /* the call ended since the admission: dropped, answered OK */
        return TPP_LINK_OK;
    }
    if (kind == (uint32_t)TPP_LINK_KIND_END) {
        s->flags = (uint8_t)(s->flags | (uint8_t)TPP_LINK_STF_END);
        (void)tpp_link_ev_raise(l, (uint32_t)TPP_LINK_EV_REQUEST_END,
                                (int32_t)m->head.call_id);
    } else {
        tpp_link_strm_grant(l, s, m->head.limit,
                            ch); /* GRANT at the caller, RGRANT at the callee: the
                                    sender's end of the stream */
    }
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_STREAMING */
