// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_rx_frag.c
 * Channel receive, part three: the fragments of spec.md section 6.2, row by row (slot or
 * none; offset 0, at next_offset, below it, above it), the progress ACK marks and the
 * description of a finished message. The tables of sections 14.3 and 6.8 for acknowledged
 * and best-effort messages are the comments of the functions.
 * @ingroup link_channel */
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_rx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

void tpp_link_chrx_mark_progress(tpp_link *l, tpp_link_rx_slot *s) {
    tpp_link_channel *c = tpp_link_chan(l, (uint32_t)(s->channel_space >> 1));
    c->pending_progress_seq = s->seq; /* a later mark overwrites the earlier one */
    c->pending_progress_offset = s->next_offset;
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_PROGRESS_ACK);
    s->progress = 0u;
}

/// A progress ACK for slot s when progress ACKs are in use (acknowledged message, not
/// both RELIABLE). @param l the link @param s the reassembly slot
static void progress_ack(tpp_link *l, tpp_link_rx_slot *s) {
    if ((s->channel_space & 1u) != 0u && !tpp_link_both_reliable(l)) {
        tpp_link_chrx_mark_progress(l, s);
    }
}

/// After an accepted fragment that does not complete the message: a progress ACK every
/// ceil(frag_window / 2) fragments. @param l the link @param s the reassembly slot
static void counted_ack(tpp_link *l, tpp_link_rx_slot *s) {
    s->progress = (uint8_t)(s->progress + 1u);
    if (s->progress >= (uint8_t)(((uint32_t)l->kept.frag_window + 1u) / 2u)) {
        progress_ack(l, s);
    }
}

/// Describes the message that slot idx now holds in full. @param l the link @param idx
/// the index of the slot @param s the slot @param m receives the message
static void describe(tpp_link *l, uint32_t idx, const tpp_link_rx_slot *s,
                     tpp_link_rx_msg *m) {
    memset(m, 0, sizeof *m);
    m->payload = tpp_link_rx_buf(l, idx);
    m->payload_len = s->total_len;
    m->channel = (uint8_t)(s->channel_space >> 1);
    m->ackreq = (uint8_t)(s->channel_space & 1u);
    m->seq = s->seq;
    m->slot = (uint8_t)idx;
    m->head.kind = s->kind;
    if (m->channel != 0u && s->kind == (uint8_t)TPP_LINK_KIND_REQUEST) {
        m->head.id = s->id;
        if (s->aux < l->kept.max_calls) { /* the callee entry holds the call_id and the
                                             deadline field of the REQUEST */
            m->head.call_id = tpp_link_in_c(l, s->aux)->call_id;
            m->head.deadline_ms = tpp_link_in_c(l, s->aux)->deadline;
        }
    } else if (m->channel != 0u && s->kind == (uint8_t)TPP_LINK_KIND_PUBLISH) {
        m->head.id = s->id;
    } else {
        m->head.call_id = s->id;
        m->head.status = s->aux; /* REPLY */
    }
}

/// No slot, offset 0: takes a slot for the first fragment (the admission of section 5.4
/// has passed). @param l the link @param p the first fragment @param h its parsed header
/// @param outcome receives STORED or BUSY @return TPP_LINK_OK, or INVALID_ARGUMENT when
/// the header or the total length does not fit
static int32_t take(tpp_link *l, const tpp_link_pkt *p, const tpp_link_msg_head *h,
                    uint32_t *outcome) {
    int32_t idx = tpp_link_chrx_alloc(l, p->channel);
    uint32_t cap =
        p->channel == 0u ? (uint32_t)TPP_LINK_CH0_BYTES : (uint32_t)l->kept.max_message;
    uint32_t n = p->body_len - h->size;
    tpp_link_rx_slot *s;
    if (h->size > p->body_len || p->total_len > cap || n >= p->total_len) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (idx < 0) { /* every slot is held: BUSY (a best-effort message is lost) */
        if (p->channel != 0u) {
            tpp_link_chrx_unreserve(l, h);
        }
        *outcome = (uint32_t)TPP_LINK_FR_BUSY;
        return TPP_LINK_OK;
    }
    s = tpp_link_rxs(l, (uint32_t)idx);
    memset(s, 0, sizeof *s);
    s->state = (uint8_t)TPP_LINK_RS_FILLING;
    s->channel_space = (uint8_t)(((uint32_t)p->channel << 1) |
                                 ((p->flags & TPP_LINK_PF_ACKREQ) != 0u ? 1u : 0u));
    s->seq = p->seq;
    s->kind = h->kind;
    s->total_len = (uint16_t)p->total_len;
    s->next_offset = (uint16_t)n;
    s->progress =
        0u; /* counted_ack below makes the first fragment the first of the count */
    if (p->channel != 0u && h->kind == (uint8_t)TPP_LINK_KIND_REQUEST) {
        s->id = h->id;
        s->aux = (uint8_t)tpp_link_chrx_entry(l, h->call_id);
    } else if (p->channel != 0u && h->kind == (uint8_t)TPP_LINK_KIND_PUBLISH) {
        s->id = h->id;
    } else if (p->channel != 0u) {
        s->id = h->call_id;
        s->aux = h->status;
    }
    memcpy(tpp_link_rx_buf(l, (uint32_t)idx), &p->body[h->size], n);
    tpp_link_chrx_touch(l, s);
    counted_ack(l, s);
    *outcome = (uint32_t)TPP_LINK_FR_STORED;
    return TPP_LINK_OK;
}

/// A slot matches: its fragment rows. A duplicate or a gap restarts the timer and asks
/// for a progress ACK; a best-effort gap frees the slot. @param l the link @param p the
/// fragment @param idx the index of the slot @param outcome receives STORED or COMPLETE
/// (left alone for a dropped fragment) @param msg receives the message on COMPLETE
/// @return TPP_LINK_OK
static int32_t fill(tpp_link *l, const tpp_link_pkt *p, uint32_t idx, uint32_t *outcome,
                    tpp_link_rx_msg *msg) {
    tpp_link_rx_slot *s = tpp_link_rxs(l, idx);
    uint32_t n = p->body_len;
    if (p->offset == s->next_offset) { /* the next fragment */
        if (p->offset + n > s->total_len) {
            tpp_link_cnt_inc(l, TPP_LINK_C_BAD_FRAGMENT);
            return TPP_LINK_OK; /* dropped silently, nothing else changes */
        }
        memcpy(&tpp_link_rx_buf(l, idx)[p->offset], p->body, n);
        s->next_offset = (uint16_t)(s->next_offset + n);
        tpp_link_chrx_touch(l, s);
        if (s->next_offset == s->total_len) {
            describe(l, idx, s, msg);
            *outcome = (uint32_t)TPP_LINK_FR_COMPLETE;
        } else {
            counted_ack(l, s);
            *outcome = (uint32_t)TPP_LINK_FR_STORED;
        }
        return TPP_LINK_OK;
    }
    tpp_link_chrx_touch(l, s);
    if (p->offset <
        s->next_offset) { /* a duplicate, even when it reaches beyond next_offset */
        tpp_link_cnt_inc(l, TPP_LINK_C_STALE_SEQ);
    } else { /* a gap */
        tpp_link_cnt_inc(l, TPP_LINK_C_GAP);
    }
    progress_ack(l, s);
    if (p->offset > s->next_offset && (s->channel_space & 1u) == 0u) {
        (void)tpp_link_chrx_free(
            l, idx); /* best effort: the message is lost, later fragments find no slot */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_chrx_fragment(tpp_link *l, const tpp_link_pkt *p,
                               const tpp_link_msg_head *h, uint32_t *outcome,
                               tpp_link_rx_msg *msg) {
    uint32_t ackreq = (p->flags & TPP_LINK_PF_ACKREQ) != 0u ? 1u : 0u;
    int32_t idx;
    if (p->channel >= l->kept.channels || outcome == NULL || msg == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *outcome = (uint32_t)TPP_LINK_FR_DROPPED;
    idx = tpp_link_chrx_find(l, p->channel, ackreq, p->seq);
    if (idx >= 0) {
        tpp_link_rx_slot *s = tpp_link_rxs(l, (uint32_t)idx);
        if (p->offset == 0u) { /* a repeat of the first fragment */
            tpp_link_chrx_touch(l, s);
            tpp_link_cnt_inc(l, TPP_LINK_C_STALE_SEQ);
            progress_ack(l, s);
            return TPP_LINK_OK;
        }
        return fill(l, p, (uint32_t)idx, outcome, msg);
    }
    if (p->offset == 0u) {
        return h == NULL ? TPP_LINK_E_INVALID_ARGUMENT : take(l, p, h, outcome);
    }
    if (ackreq != 0u) { /* no slot, an acknowledged continuation: the final ACK BUSY, in
                           every mode */
        *outcome = (uint32_t)TPP_LINK_FR_BUSY;
    } else {
        tpp_link_cnt_inc(l, TPP_LINK_C_NO_SLOT);
    }
    return TPP_LINK_OK;
}
