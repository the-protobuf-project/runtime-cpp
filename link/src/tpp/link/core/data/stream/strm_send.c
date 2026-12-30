// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_send.c
 * Streaming calls, part two: the send calls of the application (item, end, ritem) and
 * consume, with the local results in the order of spec.md section 6.7 (invalid argument;
 * no such call; NOT_OPEN; UNSUPPORTED; TOO_LARGE; NO_CODEC; WOULD_BLOCK) and the credit
 * rules 1 to 3 of section 7.7.
 * @ingroup link_stream */
#include "tpp/link/core/data/stream/strm_int.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/limits.h"
#include "tpp/link/core/mem.h"

#if TPP_LINK_STREAMING

/// The rejections after "no such call": NOT_OPEN, UNSUPPORTED (a window of either side is
/// 0), TOO_LARGE, NO_CODEC. @param l the link @param len the bytes of the payload @return
/// TPP_LINK_OK, or an error code as above
static int32_t local_check(const tpp_link *l, uint32_t len) {
    uint32_t limit = (uint32_t)l->kept.max_message;
    if (l->session.state != (uint8_t)TPP_LINK_STATE_OPEN) {
        return TPP_LINK_E_NOT_OPEN;
    }
    if (tpp_link_strm_w(l) == 0u || tpp_link_strm_pw(l) == 0u) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (l->session.peer_max_message != 0u &&
        (uint32_t)l->session.peer_max_message < limit) {
        limit = l->session.peer_max_message;
    }
    if (len > limit) {
        return TPP_LINK_E_TOO_LARGE;
    }
    return (l->session.tx_codec < 0 && len > 0u) ? TPP_LINK_E_NO_CODEC : TPP_LINK_OK;
}

/// A send that cannot go on now: counted, and the CAN_SEND flag is set (spec.md
/// section 6.7). @param l the link @return WOULD_BLOCK
static int32_t would_block(tpp_link *l) {
    tpp_link_cnt_inc(l, TPP_LINK_C_WOULD_BLOCK);
    l->session.can_send = 1u;
    return TPP_LINK_E_WOULD_BLOCK;
}

/// The item of kind into a transmit slot, when the stream has credit (rule 1); s counts
/// it. @param l the link @param kind ITEM or RITEM @param index the index of the call
/// entry @param call_id the id of the call @param channel the channel of the call
/// @param s the counters of the stream @param payload the item @param len the bytes of
/// payload
/// @return TPP_LINK_OK, or WOULD_BLOCK, or what tpp_link_chtx_queue returned
static int32_t send_item(tpp_link *l, uint32_t kind, uint32_t index, uint32_t call_id,
                         uint32_t channel, tpp_link_stream *s, const uint8_t *payload,
                         uint32_t len) {
    tpp_link_tx_req r;
    uint32_t slot = 0u;
    int32_t rc;
    if (s->sent == s->limit) {
        return would_block(l);
    }
    memset(&r, 0, sizeof r);
    r.payload = payload;
    r.payload_len = len;
    r.call_id = (uint16_t)call_id;
    r.channel = (uint8_t)channel;
    r.kind = (uint8_t)kind;
    r.ackreq = 1u;
    r.call_index = (uint8_t)index;
    rc = tpp_link_chtx_queue(l, &r, &slot); /* WOULD_BLOCK is counted there */
    if (rc == TPP_LINK_OK) {
        s->sent = (uint8_t)(s->sent + 1u);
    }
    return rc;
}

int32_t tpp_link_strm_item(tpp_link *l, uint32_t call_id, const uint8_t *payload,
                           uint32_t len) {
    int32_t i = tpp_link_strm_find_o(l, call_id);
    int32_t rc;
    tpp_link_call_out *e;
    if (payload == NULL && len > 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (i < 0) {
        return TPP_LINK_E_NOT_FOUND;
    }
    e = tpp_link_out(l, (uint32_t)i);
    rc = (e->st.flags & (uint8_t)TPP_LINK_STF_END) != 0u ? TPP_LINK_E_INVALID_ARGUMENT
                                                         : local_check(l, len);
    return rc != TPP_LINK_OK ? rc
                             : send_item(l, (uint32_t)TPP_LINK_KIND_ITEM, (uint32_t)i,
                                         call_id, e->channel, &e->st, payload, len);
}

int32_t tpp_link_strm_ritem(tpp_link *l, uint32_t call_id, const uint8_t *payload,
                            uint32_t len) {
    int32_t i = tpp_link_strm_find_i(l, call_id);
    int32_t rc;
    tpp_link_call_in *e;
    if (payload == NULL && len > 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (i < 0) {
        return TPP_LINK_E_NOT_FOUND;
    }
    e = tpp_link_in(l, (uint32_t)i);
    rc = local_check(l, len);
    return rc != TPP_LINK_OK ? rc
                             : send_item(l, (uint32_t)TPP_LINK_KIND_RITEM, (uint32_t)i,
                                         call_id, e->channel, &e->st, payload, len);
}

int32_t tpp_link_strm_end(tpp_link *l, uint32_t call_id) {
    int32_t i = tpp_link_strm_find_o(l, call_id);
    int32_t rc;
    tpp_link_call_out *e;
    if (i < 0) {
        return TPP_LINK_E_NOT_FOUND;
    }
    e = tpp_link_out(l, (uint32_t)i);
    rc = (e->st.flags & (uint8_t)TPP_LINK_STF_END) != 0u ? TPP_LINK_E_INVALID_ARGUMENT
                                                         : local_check(l, 0u);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (e->state == (uint8_t)TPP_LINK_CO_ISSUED) { /* the REQUEST holds the position
                                                      (spec.md section 14.4) */
        return would_block(l);
    }
    e->st.flags = (uint8_t)(e->st.flags | (uint8_t)TPP_LINK_STF_END);
    if (tpp_link_chtx_queue_entry(l, e->channel, (uint32_t)TPP_LINK_KIND_END,
                                  (uint32_t)i) != TPP_LINK_OK) {
        e->st.flags =
            (uint8_t)(e->st.flags |
                      (uint8_t)TPP_LINK_STF_END_WAIT); /* it reserves the position behind
                                                          the message that holds it */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_strm_consume(tpp_link *l, uint32_t side, uint32_t call_id, uint32_t n) {
    int32_t i;
    tpp_link_stream *s;
    if (n == 0u || side > 1u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    i = side == 0u ? tpp_link_strm_find_o(l, call_id) : tpp_link_strm_find_i(l, call_id);
    if (i < 0) {
        return TPP_LINK_E_NOT_FOUND;
    }
    s = side == 0u ? &tpp_link_out(l, (uint32_t)i)->st : &tpp_link_in(l, (uint32_t)i)->st;
    if (n > (uint32_t)(uint8_t)(s->received - s->consumed)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    s->consumed = (uint8_t)(s->consumed + n);
    if ((uint32_t)(uint8_t)(tpp_link_strm_cur(l, s) - s->granted) >=
        (tpp_link_strm_w(l) + 1u) / 2u) { /* rule 3 */
        s->flags = (uint8_t)(s->flags | (uint8_t)TPP_LINK_STF_GRANT_WAIT);
    }
    tpp_link_strm_flush(l);
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_STREAMING */
