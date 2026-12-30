// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_rx.c
 * Channel receive, part one: the sequence rules of spec.md section 5.2, the pending ACKs
 * of section 5.3 and the global answer for an absent channel (section 5.1). The slots are
 * in chan_rx_slot.c, the fragments in chan_rx_frag.c.
 * @ingroup link_channel */
#include "tpp/link/core/data/channel/chan_rx.h"

#include "tpp/link/core/data/channel/chan_rx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

void tpp_link_chrx_mark_final(tpp_link_channel *c) {
    c->flags = (uint8_t)((c->flags | TPP_LINK_CF_FINAL_ACK) &
                         (uint8_t)~TPP_LINK_CF_PROGRESS_ACK);
}

int32_t tpp_link_chrx_seq(tpp_link *l, const tpp_link_pkt *p, uint32_t *verdict) {
    tpp_link_channel *c;
    if (p->channel >= l->kept.channels || verdict == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, p->channel);
    *verdict = (uint32_t)TPP_LINK_SEQ_NEW;
    if ((p->flags & TPP_LINK_PF_ACKREQ) != 0u) {
        uint8_t d = (uint8_t)(p->seq - c->rcv_expected);
        if (d == 0u) {
            return TPP_LINK_OK; /* the current message */
        }
        *verdict = (uint32_t)TPP_LINK_SEQ_STALE;
        if (d == 255u && (c->flags & TPP_LINK_CF_FINISHED) !=
                             0u) { /* a copy of the message just finished */
            tpp_link_chrx_mark_final(c);
            *verdict = (uint32_t)TPP_LINK_SEQ_REPEAT;
        }
        tpp_link_cnt_inc(l, TPP_LINK_C_STALE_SEQ);
    } else if ((p->flags & TPP_LINK_PF_FRAG) == 0u ||
               p->offset == 0u) { /* a continuation is matched by its slot instead */
        if ((c->flags & TPP_LINK_CF_HAVE_BE) != 0u &&
            (uint8_t)(c->rcv_last_be - p->seq) < (uint8_t)TPP_LINK_BE_STALE) {
            *verdict = (uint32_t)TPP_LINK_SEQ_STALE;
            tpp_link_cnt_inc(l, TPP_LINK_C_STALE_SEQ);
        }
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_chrx_accept(tpp_link *l, const tpp_link_pkt *p) {
    tpp_link_channel *c;
    uint32_t i;
    if (p->channel >= l->kept.channels) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, p->channel);
    c->rcv_last_be = p->seq;
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_HAVE_BE);
    for (i = 1u; i <= (uint32_t)l->kept.rx_slots;
         i++) { /* the best-effort slot of this channel belongs to an older seq */
        const tpp_link_rx_slot *s = tpp_link_rxs_c(l, i);
        if (s->state == TPP_LINK_RS_FILLING &&
            s->channel_space == (uint8_t)(p->channel << 1)) {
            (void)tpp_link_chrx_free(l, i);
        }
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_chrx_done(tpp_link *l, uint32_t channel, uint32_t status) {
    tpp_link_channel *c;
    if (channel >= l->kept.channels) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, channel);
    c->rcv_last_status = (uint8_t)status;
    c->rcv_expected = (uint8_t)(c->rcv_expected + 1u);
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_FINISHED);
    tpp_link_chrx_mark_final(c);
    return TPP_LINK_OK;
}

int32_t tpp_link_chrx_next_ack(tpp_link *l, tpp_link_pkt *ack) {
    uint32_t ch;
    ack->type = (uint8_t)TPP_LINK_PT_ACK;
    for (ch = 0u; ch < l->kept.channels;
         ch++) { /* lowest channel first, the final ACK before the progress ACK */
        tpp_link_channel *c = tpp_link_chan(l, ch);
        ack->channel = (uint8_t)ch;
        if ((c->flags & TPP_LINK_CF_FINAL_ACK) != 0u) {
            c->flags = (uint8_t)(c->flags & (uint8_t)~TPP_LINK_CF_FINAL_ACK);
            ack->flags = 0u;
            ack->status = c->rcv_last_status;
            ack->seq = (uint8_t)(c->rcv_expected - 1u);
            return TPP_LINK_OK;
        }
        if ((c->flags & TPP_LINK_CF_PROGRESS_ACK) != 0u) {
            c->flags = (uint8_t)(c->flags & (uint8_t)~TPP_LINK_CF_PROGRESS_ACK);
            ack->flags = (uint8_t)TPP_LINK_PF_PROGRESS;
            ack->status = 0u;
            ack->seq = c->pending_progress_seq;
            ack->offset = c->pending_progress_offset;
            return TPP_LINK_OK;
        }
    }
    if ((l->session.flags2 & TPP_LINK_SF2_ABSENT_ACK) !=
        0u) { /* an absent channel number is above every channel this side has */
        l->session.flags2 =
            (uint8_t)(l->session.flags2 & (uint8_t)~TPP_LINK_SF2_ABSENT_ACK);
        ack->channel = l->session.absent_channel;
        ack->flags = 0u;
        ack->status = (uint8_t)TPP_LINK_AS_UNSUPPORTED;
        ack->seq = l->session.absent_seq;
        return TPP_LINK_OK;
    }
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_chrx_absent(tpp_link *l, uint32_t channel, uint32_t seq) {
    l->session.absent_channel =
        (uint8_t)channel; /* one global place: a newer answer replaces the older one */
    l->session.absent_seq = (uint8_t)seq;
    l->session.flags2 = (uint8_t)(l->session.flags2 | TPP_LINK_SF2_ABSENT_ACK);
    return TPP_LINK_OK;
}

int32_t tpp_link_chrx_clear(tpp_link *l) {
    uint32_t i;
    const uint8_t rx_bits = (uint8_t)(TPP_LINK_CF_FINISHED | TPP_LINK_CF_HAVE_BE |
                                      TPP_LINK_CF_FINAL_ACK | TPP_LINK_CF_PROGRESS_ACK);
    for (i = 0u; i < l->kept.channels; i++) {
        tpp_link_channel *c = tpp_link_chan(l, i);
        c->rcv_expected = 0u;
        c->rcv_last_status = 0u;
        c->rcv_last_be = 0u;
        c->pending_progress_seq = 0u;
        c->pending_progress_offset = 0u;
        c->flags = (uint8_t)(c->flags & (uint8_t)~rx_bits);
    }
    for (i = 0u; i <= (uint32_t)l->kept.rx_slots; i++) {
        memset(tpp_link_rxs(l, i), 0, sizeof(tpp_link_rx_slot));
    }
    return TPP_LINK_OK;
}
