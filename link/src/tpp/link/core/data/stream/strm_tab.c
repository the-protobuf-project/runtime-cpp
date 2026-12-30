// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_tab.c
 * Streaming calls, part one: the counters in the call entries, the lookups of the open
 * calls, the credit arithmetic and what the channel sender asks of them (spec.md
 * section 7.7).
 * @ingroup link_stream */
#include "tpp/link/core/data/stream/strm_int.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/limits.h"

#if TPP_LINK_STREAMING

int tpp_link_strm_on(const tpp_link *l) {
    return l->kept.stream_window != 0u;
}

void tpp_link_strm_o_init(tpp_link *l, tpp_link_call_out *e) {
    e->st.limit = (uint8_t)tpp_link_strm_pw(l);
    e->st.granted = (uint8_t)tpp_link_strm_w(l);
}

void tpp_link_strm_i_init(tpp_link *l, tpp_link_call_in *e) {
    e->st.limit = (uint8_t)tpp_link_strm_pw(l);
    e->st.granted = (uint8_t)tpp_link_strm_w(l);
}

int32_t tpp_link_strm_find_o(const tpp_link *l, uint32_t call_id) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *e = tpp_link_out_c(l, i);
        if ((e->state == (uint8_t)TPP_LINK_CO_ISSUED ||
             e->state == (uint8_t)TPP_LINK_CO_WAITING) &&
            (uint32_t)e->call_id == call_id) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_strm_find_i(const tpp_link *l, uint32_t call_id) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_in *e = tpp_link_in_c(l, i);
        if (e->state == (uint8_t)TPP_LINK_CI_HANDLING &&
            (uint32_t)e->call_id == call_id) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

int tpp_link_strm_alive(const tpp_link *l, uint32_t kind, uint32_t index,
                        uint32_t call_id) {
    if (index >= (uint32_t)l->kept.max_calls) {
        return 0;
    }
    if (tpp_link_strm_by_caller(kind)) {
        const tpp_link_call_out *e = tpp_link_out_c(l, index);
        return (e->state == (uint8_t)TPP_LINK_CO_ISSUED ||
                e->state == (uint8_t)TPP_LINK_CO_WAITING) &&
               (uint32_t)e->call_id == call_id;
    }
    return tpp_link_in_c(l, index)->state == (uint8_t)TPP_LINK_CI_HANDLING &&
           (uint32_t)tpp_link_in_c(l, index)->call_id == call_id;
}

void tpp_link_strm_grant(tpp_link *l, tpp_link_stream *s, uint32_t v, uint32_t channel) {
    const uint32_t d = (uint8_t)(v - s->sent);
    const int raise = d <= 15u && d > (uint32_t)(uint8_t)(s->limit - s->sent);
    if (d <= 15u) { /* the largest W: any other value is ignored (a value below the limit
                       lowers it) */
        s->limit = (uint8_t)v;
    }
    if (raise) {
        (void)tpp_link_chtx_notify(l, channel); /* CAN_SEND, when a send call answered
                                                   WOULD_BLOCK since the last one */
    }
}

int tpp_link_strm_stale(const tpp_link *l, const tpp_link_channel *c) {
    uint32_t kind, index, call_id;
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) != 0u) {
        kind = c->spare[0];
        index = c->if_slot_or_call;
        call_id = c->sent_end;
    } else {
        const tpp_link_tx_slot *s = tpp_link_txs_c(l, c->if_slot_or_call);
        kind = (uint32_t)(s->kind_flags & 15u);
        index = s->call_index;
        call_id = s->call_id;
    }
    return tpp_link_strm_kind(kind) && !tpp_link_strm_alive(l, kind, index, call_id);
}

int tpp_link_strm_waiting(const tpp_link *l, uint32_t channel) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *o = tpp_link_out_c(l, i);
        const tpp_link_call_in *n = tpp_link_in_c(l, i);
        if ((o->state == (uint8_t)TPP_LINK_CO_ISSUED ||
             o->state == (uint8_t)TPP_LINK_CO_WAITING) &&
            o->channel == channel &&
            (o->st.flags & (uint8_t)(TPP_LINK_STF_END_WAIT | TPP_LINK_STF_GRANT_WAIT)) !=
                0u) {
            return 1;
        }
        if (n->state == (uint8_t)TPP_LINK_CI_HANDLING && n->channel == channel &&
            (n->st.flags & (uint8_t)TPP_LINK_STF_GRANT_WAIT) != 0u) {
            return 1;
        }
    }
    return 0;
}

#endif /* TPP_LINK_STREAMING */
