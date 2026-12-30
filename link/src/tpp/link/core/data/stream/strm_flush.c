// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_flush.c
 * Streaming calls, part five: the messages built from a call entry (spec.md sections 7.4
 * and 7.7). A grant that is pending and an END that waits take the channel's in-flight
 * position when it is free: the grants first, then the END (a CANCEL has had its turn).
 * The first packet of one reads the entry.
 * @ingroup link_stream */
#include "tpp/link/core/data/stream/strm_int.h"

#if TPP_LINK_STREAMING

/// A call whose grant is pending asks for the position of its channel; the flag is
/// cleared when it has it. @param l the link
static void grants(tpp_link *l) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_out *o = tpp_link_out(l, i);
        tpp_link_call_in *n = tpp_link_in(l, i);
        if ((o->state == (uint8_t)TPP_LINK_CO_ISSUED ||
             o->state == (uint8_t)TPP_LINK_CO_WAITING) &&
            (o->st.flags & (uint8_t)TPP_LINK_STF_GRANT_WAIT) != 0u &&
            tpp_link_chtx_queue_entry(l, o->channel, (uint32_t)TPP_LINK_KIND_RGRANT, i) ==
                TPP_LINK_OK) {
            o->st.flags = (uint8_t)(o->st.flags & (uint8_t)~TPP_LINK_STF_GRANT_WAIT);
        }
        if (n->state == (uint8_t)TPP_LINK_CI_HANDLING &&
            (n->st.flags & (uint8_t)TPP_LINK_STF_GRANT_WAIT) != 0u &&
            tpp_link_chtx_queue_entry(l, n->channel, (uint32_t)TPP_LINK_KIND_GRANT, i) ==
                TPP_LINK_OK) {
            n->st.flags = (uint8_t)(n->st.flags & (uint8_t)~TPP_LINK_STF_GRANT_WAIT);
        }
    }
}

void tpp_link_strm_flush(tpp_link *l) {
    uint32_t i;
    if (l->session.state != (uint8_t)TPP_LINK_STATE_OPEN) {
        return;
    }
    grants(l);
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        tpp_link_call_out *o = tpp_link_out(l, i);
        if ((o->state == (uint8_t)TPP_LINK_CO_ISSUED ||
             o->state == (uint8_t)TPP_LINK_CO_WAITING) &&
            (o->st.flags & (uint8_t)TPP_LINK_STF_END_WAIT) != 0u &&
            tpp_link_chtx_queue_entry(l, o->channel, (uint32_t)TPP_LINK_KIND_END, i) ==
                TPP_LINK_OK) {
            o->st.flags = (uint8_t)(o->st.flags & (uint8_t)~TPP_LINK_STF_END_WAIT);
        }
    }
}

int tpp_link_strm_snapshot(tpp_link *l, tpp_link_channel *c) {
    const uint32_t kind = c->spare[0];
    const uint32_t index = c->if_slot_or_call;
    tpp_link_stream *s;
    uint32_t call_id;
    if (!tpp_link_strm_by_caller(kind) && kind != (uint32_t)TPP_LINK_KIND_GRANT) {
        return 0;
    }
    if (index >= (uint32_t)l->kept.max_calls) {
        return 0;
    }
    s = tpp_link_strm_by_caller(kind) ? &tpp_link_out(l, index)->st
                                      : &tpp_link_in(l, index)->st;
    call_id = tpp_link_strm_by_caller(kind) ? tpp_link_out_c(l, index)->call_id
                                            : tpp_link_in_c(l, index)->call_id;
    if (!tpp_link_strm_alive(l, kind, index, call_id)) {
        return 0;
    }
    c->sent_end = (uint16_t)call_id;
    if (kind !=
        (uint32_t)
            TPP_LINK_KIND_END) { /* a grant is built when it is taken: it carries the
                                    current limit, and that is now granted (rule 4) */
        c->spare[1] = tpp_link_strm_cur(l, s);
        s->granted = c->spare[1];
        s->flags = (uint8_t)(s->flags & (uint8_t)~TPP_LINK_STF_GRANT_WAIT);
    }
    return 1;
}

#endif /* TPP_LINK_STREAMING */
