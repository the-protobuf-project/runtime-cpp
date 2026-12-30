// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_build.c
 * Channel send, part two: which DATA packet a channel offers next (spec.md sections 5.5
 * and 6.1): a due retransmission of the acknowledged message in flight, the next packet
 * of the best-effort message, then the first pass of the acknowledged message, inside the
 * fragment window. Taking a packet arms the retransmission timer (section 6.4).
 * @ingroup link_channel */
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/trace_msg.h"
#include "tpp/link/security/sec.h"

/// True when the fragment window allows another packet (spec.md section 6.1): fewer than
/// the peer's frag_window fragments outstanding. @param l the link @param c the channel
/// @param size the packet size @param m the message @return 1 when another packet may go,
/// else 0
static int window_ok(const tpp_link *l, const tpp_link_channel *c, uint32_t size,
                     const tpp_link_chtx_msg *m) {
    uint32_t off = c->acked_offset;
    uint32_t count = 0u;
    if ((c->flags & TPP_LINK_CF_FRAGMENTED) == 0u || tpp_link_both_reliable(l)) {
        return 1;
    }
    while (off < c->next_offset && count < (uint32_t)l->session.peer_frag_window) {
        uint32_t n = 0u;
        uint32_t frag = 0u;
        if (tpp_link_chtx_cut(size, m->head_size, m->length, off, &n, &frag) !=
                TPP_LINK_OK ||
            n == 0u) {
            break;
        }
        off += n;
        count++;
    }
    return count < (uint32_t)l->session.peer_frag_window;
}

/// Bookkeeping of a taken packet of the acknowledged message in flight: offsets, window
/// state, the timer, Waiting after the last packet. @param l the link @param c the
/// channel @param s the transmit slot, or NULL for a message built from a call entry
/// @param size the packet size @param length the payload bytes of the message @param n
/// the payload bytes the packet carries @param frag 1 for a fragment, else 0
static void taken(tpp_link *l, tpp_link_channel *c, tpp_link_tx_slot *s, uint32_t size,
                  uint32_t length, uint32_t n, uint32_t frag) {
    if ((c->flags & TPP_LINK_CF_RETX) != 0u) {
        tpp_link_cnt_inc(l, TPP_LINK_C_RETRANSMITS); /* a packet taken again after a
                                                        retransmission timer expired */
    }
    if (frag != 0u) {
        c->flags = (uint8_t)(c->flags | TPP_LINK_CF_FRAGMENTED);
    }
    c->next_offset = (uint16_t)(c->next_offset + n);
    if (c->next_offset > c->sent_end) {
        c->sent_end = c->next_offset;
    }
    if (c->next_offset >= c->sent_end) {
        c->flags =
            (uint8_t)(c->flags & (uint8_t)~TPP_LINK_CF_RETX); /* caught up with what was
                                                                 sent before */
    }
    c->timer = tpp_link_now(l) + c->current_timeout;
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_TIMER);
    c->if_state =
        (uint8_t)(c->next_offset >= length ? TPP_LINK_IF_WAITING : TPP_LINK_IF_SENDING);
    if (s != NULL) {
        s->packet_size = (uint16_t)size;
        s->state = (uint8_t)(c->if_state == TPP_LINK_IF_WAITING ? TPP_LINK_TS_WAIT_ACK
                                                                : TPP_LINK_TS_SENDING);
    }
}

/// The next packet of the acknowledged message in flight of ch, of the class asked for:
/// retx 1 a retransmission, 0 a first pass. @param l the link @param ch the channel
/// @param retx 1 for a retransmission, 0 for a first pass @param out where the packet is
/// written @param cap the bytes at out @param len receives the size of the packet @return
/// TPP_LINK_OK, or NOT_FOUND when there is none
static int32_t build_ack(tpp_link *l, uint32_t ch, uint32_t retx, uint8_t *out,
                         uint32_t cap, uint32_t *len) {
    tpp_link_channel *c = tpp_link_chan(l, ch);
    int cancel = (c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) != 0u;
    tpp_link_tx_slot *s = NULL;
    uint32_t size = 0u;
    uint32_t n = 0u;
    uint32_t frag = 0u;
    uint16_t keep;
    tpp_link_chtx_msg m;
    if (c->if_state != TPP_LINK_IF_SENDING ||
        ((c->flags & TPP_LINK_CF_RETX) != 0u ? 1u : 0u) != retx) {
        return TPP_LINK_E_NOT_FOUND;
    }
    if (cancel ? !tpp_link_chtx_load_entry(l, c, &m)
               : c->if_slot_or_call > l->kept.tx_slots) {
        if (cancel && tpp_link_chtx_entry_kind(c) != 0u) {
            (void)tpp_link_chtx_drop_entry(
                l, ch); /* its call is gone before the first packet: nothing to send, the
                           position is free */
        }
        return TPP_LINK_E_NOT_FOUND;
    }
    if (!cancel) {
        s = tpp_link_txs(l, c->if_slot_or_call);
        tpp_link_chtx_load_slot(l, c->if_slot_or_call, &m);
    }
    (void)tpp_link_chtx_packet_size(l, &size);
#if TPP_LINK_SECURITY
    size = tpp_link_sec_size(
        l, ch, m.kind,
        size); /* a message that travels sealed has 21 bytes less (spec.md section 4.2) */
#endif
    if (s != NULL && s->packet_size != 0u) {
        size = s->packet_size; /* a message started keeps its packet size */
    } else if (m.has_head != 0u &&
               m.kind == (uint8_t)TPP_LINK_KIND_REQUEST) { /* the deadline field is the
                                                              time remaining when the
                                                              first packet is taken */
        uint32_t left = 0u;
        /* A REQUEST is no CANCEL, so s is set. */
        /* NOLINTBEGIN(clang-analyzer-core.NullDereference) */
        if (tpp_link_caller_request(l, s->call_index, &left) != TPP_LINK_OK) {
            /* NOLINTEND(clang-analyzer-core.NullDereference) */
            return TPP_LINK_E_NOT_FOUND;
        }
        m.head.deadline_ms = left;
        m.head_size = tpp_link_chtx_head_size(&m.head);
        tpp_link_txs_set_deadline(s, left);
    }
    if (!window_ok(l, c, size, &m) ||
        tpp_link_chtx_emit(&m, ch, c->if_seq, 1u, size, c->next_offset, out, cap, len, &n,
                           &frag) != TPP_LINK_OK) {
        return TPP_LINK_E_NOT_FOUND;
    }
    keep = c->sent_end;
    TPP_LINK_TR_TAKEN(l, ch, c, &m, n);
    taken(l, c, s, size, m.length, n, frag);
    if (cancel && tpp_link_chtx_entry_kind(c) != 0u) {
        c->sent_end = keep; /* the call id of the message built from an entry */
        c->flags = (uint8_t)(c->flags & (uint8_t)~TPP_LINK_CF_RETX);
    }
    return TPP_LINK_OK;
}

/// The next packet of the oldest best-effort message of ch; the slot is freed with its
/// last packet. *freed is set then. @param l the link @param ch the channel @param out
/// where the packet is written @param cap the bytes at out @param len receives the size
/// of the packet @param freed set to 1 when the slot was freed @return TPP_LINK_OK, or
/// NOT_FOUND when there is none
TPP_LINK_NOINLINE static int32_t build_be(tpp_link *l, uint32_t ch, uint8_t *out,
                                          uint32_t cap, uint32_t *len, uint32_t *freed) {
    const tpp_link_channel *c = tpp_link_chan_c(l, ch);
    uint32_t i, best = 0u, age = 0u, size = 0u, n = 0u, frag = 0u;
    tpp_link_tx_slot *s;
    tpp_link_chtx_msg m;
    for (i = 1u; i <= (uint32_t)l->kept.tx_slots;
         i++) { /* the oldest is the one furthest behind the next seq */
        const tpp_link_tx_slot *t = tpp_link_txs_c(l, i);
        uint32_t a = (uint32_t)(uint8_t)(c->snd_next_be - t->seq);
        if ((t->state == TPP_LINK_TS_QUEUED || t->state == TPP_LINK_TS_SENDING) &&
            t->channel == ch && (t->kind_flags & 0x10u) == 0u && a > age) {
            best = i;
            age = a;
        }
    }
    if (best == 0u) {
        return TPP_LINK_E_NOT_FOUND;
    }
    s = tpp_link_txs(l, best);
    tpp_link_chtx_load_slot(l, best, &m);
    (void)tpp_link_chtx_packet_size(l, &size);
#if TPP_LINK_SECURITY
    size = tpp_link_sec_size(l, ch, m.kind, size);
#endif
    size = s->packet_size != 0u ? s->packet_size : size;
    if (tpp_link_chtx_emit(&m, ch, s->seq, 0u, size, s->next_offset, out, cap, len, &n,
                           &frag) != TPP_LINK_OK) {
        return TPP_LINK_E_NOT_FOUND;
    }
    TPP_LINK_TR_BE(l, ch, s, &m, n);
    s->packet_size = (uint16_t)size;
    s->next_offset = (uint16_t)(s->next_offset + n);
    if (s->next_offset >= s->length) { /* nothing is kept after the last packet */
        memset(s, 0, sizeof *s);
        *freed = 1u;
    } else {
        s->state = (uint8_t)TPP_LINK_TS_SENDING;
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    uint32_t limit = l->session.state == TPP_LINK_STATE_OPEN
                         ? (uint32_t)l->kept.channels
                         : 1u; /* ESTABLISHED: channel 0 only */
    uint32_t ch;
    for (ch = 0u; ch < limit; ch++) {
        uint32_t freed = 0u;
        int32_t rc = build_ack(l, ch, 1u, out, cap, len); /* (a) a due retransmission */
        if (rc != TPP_LINK_OK) {
            rc = build_be(l, ch, out, cap, len,
                          &freed); /* (b) the next packet of the best-effort message */
        }
        if (rc != TPP_LINK_OK) {
            rc = build_ack(l, ch, 0u, out, cap,
                           len); /* (c) the first pass of the acknowledged message */
        }
        if (rc == TPP_LINK_OK) {
            if (freed != 0u) {
                (void)tpp_link_chtx_notify(l, ch);
            }
            return TPP_LINK_OK;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}
