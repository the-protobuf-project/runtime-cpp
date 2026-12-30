// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_ack.c
 * Channel send, part three: ACKs at the sender (every row of spec.md section 6.3), BUSY
 * (section 6.6) and the timers of section 6.4: the retransmission timer with its two
 * modes (progress ACKs in use, both sides RELIABLE; they differ only in the policy values
 * and in acked_offset staying 0), the retries, the loss of the session, and the resend as
 * a new message after BUSY.
 * @ingroup link_channel */
#include "tpp/link/core/data/channel/chan_tx.h"

#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/trace_msg.h"

/// The message of channel ends: fills *done, frees the slot and the in-flight position
/// (and its timer). @param l the link @param ch the channel @param status the final ACK
/// status @param done receives the end of the message
static void finish(tpp_link *l, uint32_t ch, uint32_t status, tpp_link_tx_done *done) {
    tpp_link_channel *c = tpp_link_chan(l, ch);
    memset(done, 0, sizeof *done);
    done->channel = (uint8_t)ch;
    done->ackreq = 1u;
    done->status = (uint8_t)status;
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) !=
        0u) { /* built from its call entry: no slot */
        const uint8_t kind = tpp_link_chtx_entry_kind(
            c); /* END, GRANT or RGRANT: its call id is in sent_end; 0 for a CANCEL */
        done->kind = kind != 0u ? kind : (uint8_t)TPP_LINK_KIND_CANCEL;
        done->call_index = c->if_slot_or_call;
        done->cancel = kind == 0u ? 1u : 0u;
        done->call_id = kind != 0u ? c->sent_end
                                   : (c->if_slot_or_call < l->kept.max_calls
                                          ? tpp_link_out_c(l, c->if_slot_or_call)->call_id
                                          : 0u);
        if (TPP_LINK_STREAMING) {
            c->sent_end = 0u;
            c->spare[0] = 0u;
        }
    } else {
        tpp_link_tx_slot *s = tpp_link_txs(l, c->if_slot_or_call);
        done->user = s->user;
        done->on_result = s->on_result;
        done->id = s->id;
        done->call_id = s->call_id;
        done->kind = (uint8_t)(s->kind_flags & 15u);
        done->call_index = s->call_index;
        memset(s, 0, sizeof *s);
    }
    c->if_state = (uint8_t)TPP_LINK_IF_IDLE;
    c->flags =
        (uint8_t)(c->flags & (uint8_t)~(TPP_LINK_CF_CANCEL_IN_FLIGHT | TPP_LINK_CF_TIMER |
                                        TPP_LINK_CF_FRAGMENTED | TPP_LINK_CF_RETX));
}

/// A final ACK BUSY for the message in flight: the slot is kept and the BUSY timer runs;
/// the 9th send ends with BUSY (spec.md section 6.6). @param l the link @param ch the
/// channel @param done receives the end of the message when it ends @return TPP_LINK_OK
/// when the message ended, else NOT_FOUND
static int32_t busy(tpp_link *l, uint32_t ch, tpp_link_tx_done *done) {
    tpp_link_channel *c = tpp_link_chan(l, ch);
    uint32_t delay = 0u;
    if (c->if_sends >= (uint8_t)TPP_LINK_MAX_SENDS ||
        tpp_link_strm_stale(
            l,
            c)) { /* the 9th send, or a stream message of a call that ended: no resend */
        finish(l, ch, (uint32_t)TPP_LINK_AS_BUSY, done);
        return TPP_LINK_OK;
    }
    (void)tpp_link_chtx_busy_delay(c->if_sends, &delay);
    c->if_state = (uint8_t)
        TPP_LINK_IF_BUSY_WAIT; /* the message holds no seq now: the BUSY consumed it */
    c->timer = tpp_link_now(l) + delay;
    c->flags = (uint8_t)((c->flags | TPP_LINK_CF_TIMER) & (uint8_t)~TPP_LINK_CF_RETX);
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) == 0u) {
        tpp_link_txs(l, c->if_slot_or_call)->state = (uint8_t)TPP_LINK_TS_BUSY_WAIT;
    }
    return TPP_LINK_E_NOT_FOUND;
}

/// A progress ACK (the rows of spec.md section 6.3 after the final ACK rows). @param l
/// the link @param c the channel @param ack the progress ACK @param matches non-zero when
/// the ACK names the message in flight and a packet of it was taken
static void progress(tpp_link *l, tpp_link_channel *c, const tpp_link_pkt *ack,
                     int matches) {
    uint32_t timeout = 0u;
    uint32_t retries = 0u;
    uint32_t cap = 0u;
    uint32_t length = ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) == 0u && matches)
                          ? tpp_link_txs_c(l, c->if_slot_or_call)->length
                          : 0u;
    if (tpp_link_both_reliable(l) || !matches ||
        (c->flags & TPP_LINK_CF_FRAGMENTED) == 0u) {
        tpp_link_cnt_inc(l, TPP_LINK_C_UNSOLICITED_ACK);
    } else if (ack->offset > c->sent_end || ack->offset >= length) {
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_ACK);
    } else if (ack->offset > c->acked_offset) { /* an advance; a repeat or a stale copy
                                                   changes nothing and counts nothing */
        c->acked_offset = (uint16_t)ack->offset;
        if (c->next_offset < ack->offset) {
            c->next_offset = (uint16_t)ack->offset;
        }
        (void)tpp_link_chtx_policy(l, &timeout, &retries, &cap);
        c->if_retries = 0u;
        c->current_timeout = (uint16_t)timeout;
        c->timer = tpp_link_now(l) + timeout;
        c->flags = (uint8_t)(c->flags | TPP_LINK_CF_TIMER);
    }
}

/// True when a packet of the message in flight was taken (spec.md section 6.3): all of it
/// was (Waiting), or it is being sent and its timer is armed or it awaits a
/// retransmission; a message that waits for its first packet, a resend after BUSY
/// included, has neither flag. @param c the channel
/// @return 1 when a packet was taken, else 0
static int packet_taken(const tpp_link_channel *c) {
    return c->if_state == TPP_LINK_IF_WAITING ||
           (c->if_state == TPP_LINK_IF_SENDING &&
            (c->flags & (uint8_t)(TPP_LINK_CF_TIMER | TPP_LINK_CF_RETX)) != 0u);
}

int32_t tpp_link_chtx_on_ack(tpp_link *l, const tpp_link_pkt *ack,
                             tpp_link_tx_done *done) {
    tpp_link_channel *c;
    int matches;
    if (ack->channel >= l->kept.channels) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, ack->channel);
    matches = packet_taken(c) && c->if_seq == ack->seq;
    if ((ack->flags & TPP_LINK_PF_PROGRESS) != 0u) {
        progress(l, c, ack, matches);
        return TPP_LINK_E_NOT_FOUND;
    }
    if (!matches) {
        tpp_link_cnt_inc(l, TPP_LINK_C_UNSOLICITED_ACK);
        return TPP_LINK_E_NOT_FOUND;
    }
    TPP_LINK_TR_ACKED(l, c, ack);
    if (ack->status == (uint8_t)TPP_LINK_AS_BUSY) {
        return busy(l, ack->channel, done);
    }
    finish(l, ack->channel, ack->status, done);
    return TPP_LINK_OK;
}

/// The BUSY delay is over: the same message again as a new message, with the next seq
/// (spec.md section 6.6). @param l the link @param c the channel
static void resend(tpp_link *l, tpp_link_channel *c) {
    c->if_sends = (uint8_t)(c->if_sends + 1u);
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) == 0u) {
        tpp_link_tx_slot *s = tpp_link_txs(l, c->if_slot_or_call);
        s->state = (uint8_t)TPP_LINK_TS_QUEUED;
        s->packet_size = 0u; /* the packet size is read again with its first packet */
        s->seq = c->snd_next_ack;
    }
    tpp_link_chtx_begin(l, c);
}

int32_t tpp_link_chtx_on_timer(tpp_link *l, uint32_t channel, tpp_link_tx_done *done) {
    tpp_link_channel *c;
    uint32_t timeout = 0u;
    uint32_t retries = 0u;
    uint32_t cap = 0u;
    (void)done; /* no message ends by a timer: it either goes on or the session is lost */
    if (channel >= l->kept.channels) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, channel);
    if ((c->flags & TPP_LINK_CF_TIMER) == 0u ||
        !tpp_link_time_due(tpp_link_now(l), c->timer)) {
        return TPP_LINK_E_NOT_FOUND;
    }
    c->flags =
        (uint8_t)(c->flags & (uint8_t)~TPP_LINK_CF_TIMER); /* armed again only when the
                                                              next packet is taken */
    if (c->if_state == TPP_LINK_IF_BUSY_WAIT) {
        resend(l, c);
        return TPP_LINK_E_NOT_FOUND;
    }
    (void)tpp_link_chtx_policy(l, &timeout, &retries, &cap);
    if (c->if_retries >= retries) {
        (void)tpp_link_ev_request_loss(l, (uint32_t)TPP_LINK_LOST_RETRIES);
        return TPP_LINK_E_NOT_FOUND;
    }
    c->if_retries = (uint8_t)(c->if_retries + 1u);
    timeout = (uint32_t)c->current_timeout * 2u;
    c->current_timeout = (uint16_t)(timeout < cap ? timeout : cap);
    c->next_offset = c->acked_offset; /* from the last acknowledged offset; with both
                                         sides RELIABLE that is 0 */
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_RETX);
    c->if_state = (uint8_t)TPP_LINK_IF_SENDING;
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) == 0u) {
        tpp_link_txs(l, c->if_slot_or_call)->state = (uint8_t)TPP_LINK_TS_SENDING;
    }
    return TPP_LINK_E_NOT_FOUND;
}
