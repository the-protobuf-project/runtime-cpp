// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_msg.c
 * Channel send, part four: the message a channel is sending as the packet builder sees
 * it, and how it is cut into packets (spec.md section 6.1): the header size, the payload
 * of a packet at an offset, loading a message from its transmit slot or call entry, and
 * writing one packet.
 * @ingroup link_channel */
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/stream/strm.h"

/// Bytes of a varint of v (v up to 2^21 - 1). @param v the value @return 1, 2 or 3
static uint32_t vlen(uint32_t v) {
    return v < 0x80u ? 1u : (v < 0x4000u ? 2u : 3u);
}

uint32_t tpp_link_chtx_head_size(const tpp_link_msg_head *h) {
    switch (h->kind) {
        case TPP_LINK_KIND_PUBLISH:
            return vlen(h->id);
        case TPP_LINK_KIND_REQUEST:
            return vlen(h->id) + 2u + vlen(h->deadline_ms);
        case TPP_LINK_KIND_REPLY:
            return 3u;
#if TPP_LINK_STREAMING
        case TPP_LINK_KIND_ITEM:
        case TPP_LINK_KIND_END:
        case TPP_LINK_KIND_RITEM:
#endif
        case TPP_LINK_KIND_CANCEL:
            return 2u;
#if TPP_LINK_STREAMING
        case TPP_LINK_KIND_GRANT:
        case TPP_LINK_KIND_RGRANT:
            return 3u;
#endif
        default:
            return 0u;
    }
}

int32_t tpp_link_chtx_cut(uint32_t size, uint32_t head, uint32_t length, uint32_t offset,
                          uint32_t *n, uint32_t *frag) {
    uint32_t room = 0u;
    *frag = 0u;
    *n = 0u;
    if (offset == 0u && 3u + head + length <= size) {
        *n = length; /* a whole message */
        return TPP_LINK_OK;
    }
    *frag = 1u;
    if (offset >= length ||
        tpp_link_pkt_room(size, offset, offset == 0u ? vlen(length) + head : 0u, &room) !=
            TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *n = room < length - offset ? room : length - offset;
    return TPP_LINK_OK;
}

/* Fills m from transmit slot idx; a REQUEST carries the deadline field of its first
 * packet. */
void tpp_link_chtx_load_slot(tpp_link *l, uint32_t idx, tpp_link_chtx_msg *m) {
    const tpp_link_tx_slot *s = tpp_link_txs_c(l, idx);
    memset(m, 0, sizeof *m);
    m->kind = (uint8_t)(s->kind_flags & 15u);
    m->has_head = s->channel != 0u ? 1u : 0u;
    m->data = tpp_link_tx_buf(l, idx);
    m->length = s->length;
    m->head.kind = m->kind;
    m->head.id = s->id;
    m->head.call_id = s->call_id;
    m->head.status = s->status;
    if (m->has_head != 0u &&
        m->kind ==
            (uint8_t)
                TPP_LINK_KIND_REQUEST) { /* on channel 0 the kind nibble is an opcode */
        m->head.deadline_ms = tpp_link_txs_deadline(s);
        m->head.status = 0u;
    }
    m->head_size = m->has_head != 0u ? tpp_link_chtx_head_size(&m->head) : 0u;
}

/* Fills m from the call entry of the message in flight that is built from one (spare[0]
 * is its kind, 0 for a CANCEL). False when the entry is not there. */
int tpp_link_chtx_load_entry(tpp_link *l, tpp_link_channel *c, tpp_link_chtx_msg *m) {
    const uint8_t kind = tpp_link_chtx_entry_kind(c) != 0u
                             ? tpp_link_chtx_entry_kind(c)
                             : (uint8_t)TPP_LINK_KIND_CANCEL;
    if (c->if_slot_or_call >= l->kept.max_calls ||
        (kind != (uint8_t)TPP_LINK_KIND_CANCEL && c->sent_end == 0u &&
         !tpp_link_strm_snapshot(l, c))) {
        return 0;
    }
    memset(m, 0, sizeof *m);
    m->kind = kind;
    m->has_head = 1u;
    m->head.kind = m->kind;
    if (TPP_LINK_STREAMING) {
        m->head.limit = c->spare[1];
    }
    m->head.call_id = kind == (uint8_t)TPP_LINK_KIND_CANCEL
                          ? tpp_link_out_c(l, c->if_slot_or_call)->call_id
                          : c->sent_end;
    m->head_size = tpp_link_chtx_head_size(&m->head);
    return 1;
}

/* Writes the packet of m at offset into out; *n is the payload bytes it carries. */
int32_t tpp_link_chtx_emit(const tpp_link_chtx_msg *m, uint32_t channel, uint32_t seq,
                           uint32_t ackreq, uint32_t size, uint32_t offset, uint8_t *out,
                           uint32_t cap, uint32_t *len, uint32_t *n, uint32_t *frag) {
    tpp_link_pkt p;
    if (tpp_link_chtx_cut(size, m->head_size, m->length, offset, n, frag) !=
        TPP_LINK_OK) {
        return TPP_LINK_E_NOT_FOUND;
    }
    memset(&p, 0, sizeof p);
    p.channel = (uint8_t)channel;
    p.kind = m->kind;
    p.seq = (uint8_t)seq;
    p.flags = (uint8_t)((*frag != 0u ? (uint32_t)TPP_LINK_PF_FRAG : 0u) |
                        (ackreq != 0u ? (uint32_t)TPP_LINK_PF_ACKREQ : 0u));
    p.offset = offset;
    p.total_len = m->length;
    p.body = m->data != NULL ? &m->data[offset] : NULL;
    p.body_len = *n;
    return tpp_link_pkt_put_data(&p,
                                 (offset == 0u && m->has_head != 0u) ? &m->head : NULL,
                                 out, cap, len) == TPP_LINK_OK
               ? TPP_LINK_OK
               : TPP_LINK_E_NOT_FOUND;
}
