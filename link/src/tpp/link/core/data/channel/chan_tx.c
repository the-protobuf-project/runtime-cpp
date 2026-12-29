/** @file link/src/tpp/link/core/data/channel/chan_tx.c
 * Channel send, part one: accepting a message into a transmit slot, the CANCEL that takes the in-flight position without a slot, dropping a
 * queued message and backpressure (spec.md sections 6.7 and 5.2). Packets are built in chan_tx_build.c, ACKs and
 * timers are handled in chan_tx_ack.c.
 * @ingroup link_channel */
#include "tpp/link/core/data/channel/chan_tx.h"

#include "tpp/link/core/api.h"
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/trace_msg.h"

/* True when an issued call of channel was cancelled and has not got the final ACK of its CANCEL, or a message built from a call entry waits for the position: sends of the channel wait (spec.md 6.7, 7.7). */
static int cancelling(const tpp_link *l, uint32_t channel) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *e = tpp_link_out_c(l, i);
        if (e->state == TPP_LINK_CO_CANCELLING && e->channel == channel) {
            return 1;
        }
    }
    return tpp_link_strm_waiting(l, channel);
}

/* The free transmit slot for a message of channel: slot 0 for channel 0, else the first free of the pool; NOT_FOUND when none. */
static int32_t free_slot(const tpp_link *l, uint32_t channel) {
    uint32_t i;
    if (channel == 0u) {
        return tpp_link_txs_c(l, 0u)->state == TPP_LINK_TS_FREE ? 0 : TPP_LINK_E_NOT_FOUND;
    }
    for (i = 1u; i <= (uint32_t)l->kept.tx_slots; i++) {
        if (tpp_link_txs_c(l, i)->state == TPP_LINK_TS_FREE) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

/* A send call that cannot go on now: counted, and the CAN_SEND flag is set (spec.md section 6.7). */
static int32_t would_block(tpp_link *l) {
    tpp_link_cnt_inc(l, TPP_LINK_C_WOULD_BLOCK);
    l->session.can_send = 1u;
    return TPP_LINK_E_WOULD_BLOCK;
}

int32_t tpp_link_chtx_queue(tpp_link *l, const tpp_link_tx_req *r, uint32_t *slot) {
    uint32_t limit;
    int32_t idx;
    tpp_link_channel *c;
    tpp_link_tx_slot *s;
    if (r == NULL || slot == NULL || r->channel >= l->kept.channels || (r->payload == NULL && r->payload_len > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    limit = r->channel == 0u ? (uint32_t)TPP_LINK_CH0_BYTES : (uint32_t)l->kept.max_message;
    if (r->channel != 0u && l->session.peer_max_message < limit) {
        limit = l->session.peer_max_message;
    }
    if (r->payload_len > limit) {
        return TPP_LINK_E_TOO_LARGE;
    }
    c = tpp_link_chan(l, r->channel);
    idx = free_slot(l, r->channel);
    if (idx < 0 || (r->ackreq != 0u && (c->if_state != TPP_LINK_IF_IDLE || cancelling(l, r->channel)))) {
        return would_block(l);
    }
    s = tpp_link_txs(l, (uint32_t)idx);
    memset(s, 0, sizeof *s);
    s->user = r->user;
    s->on_result = r->on_result;
    s->length = (uint16_t)r->payload_len;
    s->id = r->id;
    s->call_id = r->call_id;
    s->state = (uint8_t)TPP_LINK_TS_QUEUED;
    s->channel = r->channel;
    s->kind_flags = (uint8_t)((r->kind & 15u) | (r->ackreq != 0u ? 0x10u : 0u));
    s->call_index = r->call_index;
    s->status = r->status;
    if (r->payload_len > 0u) {
        memcpy(tpp_link_tx_buf(l, (uint32_t)idx), r->payload, r->payload_len);
    }
    if (r->ackreq != 0u) {
        c->if_slot_or_call = (uint8_t)idx;
        c->if_sends = 1u;
        tpp_link_chtx_begin(l, c);
        s->seq = c->if_seq;
    } else {
        s->seq = c->snd_next_be;
        c->snd_next_be = (uint8_t)(c->snd_next_be + 1u);
    }
    *slot = (uint32_t)idx;
    TPP_LINK_TR_QUEUED(l, r);
    return TPP_LINK_OK;
}

#if !TPP_LINK_STREAMING
static /* a build without streaming has only the CANCEL, which queue_cancel below passes: the kind folds away */
#endif
int32_t tpp_link_chtx_queue_entry(tpp_link *l, uint32_t channel, uint32_t kind, uint32_t call_index) {
    tpp_link_channel *c;
    if (channel == 0u || channel >= l->kept.channels || call_index >= (uint32_t)l->kept.max_calls) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, channel);
    if (c->if_state != TPP_LINK_IF_IDLE) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    c->if_slot_or_call = (uint8_t)call_index;
    c->if_sends = 1u;
    tpp_link_chtx_begin(l, c);
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_CANCEL_IN_FLIGHT);
    if (TPP_LINK_STREAMING) {
        c->spare[0] = kind == (uint32_t)TPP_LINK_KIND_CANCEL ? 0u : (uint8_t)kind; /* what is in flight: END, GRANT, RGRANT or a CANCEL (0) */
    }
    TPP_LINK_TR_ENTRY(l, channel, kind, call_index);
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_queue_cancel(tpp_link *l, uint32_t channel, uint32_t call_index) {
    return tpp_link_chtx_queue_entry(l, channel, (uint32_t)TPP_LINK_KIND_CANCEL, call_index);
}

int32_t tpp_link_chtx_drop(tpp_link *l, uint32_t slot) {
    tpp_link_tx_slot *s;
    tpp_link_channel *c;
    if (slot == 0u || slot > (uint32_t)l->kept.tx_slots || tpp_link_txs_c(l, slot)->state == TPP_LINK_TS_FREE) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    s = tpp_link_txs(l, slot);
    c = tpp_link_chan(l, s->channel);
    if ((s->kind_flags & 0x10u) != 0u) {
        if (c->if_slot_or_call != slot || (s->state != TPP_LINK_TS_QUEUED && s->state != TPP_LINK_TS_BUSY_WAIT)) {
            return TPP_LINK_E_BAD_STATE; /* a packet was taken: the message goes on until its final ACK */
        }
        if (s->state == TPP_LINK_TS_QUEUED) {
            c->snd_next_ack = (uint8_t)(c->snd_next_ack - 1u); /* never taken: its seq goes back (spec.md section 5.2) */
        } /* in BusyWait the BUSY consumed the old seq and the resend has none yet: nothing to give back */
        c->if_state = (uint8_t)TPP_LINK_IF_IDLE;
        c->flags = (uint8_t)(c->flags & (uint8_t)~(TPP_LINK_CF_TIMER | TPP_LINK_CF_FRAGMENTED | TPP_LINK_CF_RETX));
    } else if (s->state != TPP_LINK_TS_QUEUED) {
        return TPP_LINK_E_BAD_STATE;
    }
    memset(s, 0, sizeof *s);
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_can_send(const tpp_link *l, uint32_t channel) {
    if (channel >= l->kept.channels) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_link_chan_c(l, channel)->if_state != TPP_LINK_IF_IDLE || cancelling(l, channel) || free_slot(l, channel) < 0) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_notify(tpp_link *l, uint32_t channel) {
    TPP_LINK_UNUSED(channel); /* the flag is one for the whole link: any slot or in-flight position that became free ends the wait */
    if (l->session.can_send != 0u) {
        l->session.can_send = 0u;
        (void)tpp_link_ev_raise(l, TPP_LINK_EV_CAN_SEND, 0); /* the event has no argument (spec.md section 6.7) */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_clear(tpp_link *l) {
    uint32_t i;
    const uint8_t tx_bits = (uint8_t)(TPP_LINK_CF_CANCEL_IN_FLIGHT | TPP_LINK_CF_TIMER | TPP_LINK_CF_FRAGMENTED | TPP_LINK_CF_RETX);
    for (i = 0u; i < l->kept.channels; i++) {
        tpp_link_channel *c = tpp_link_chan(l, i);
        c->timer = 0u;
        c->acked_offset = 0u;
        c->next_offset = 0u;
        c->sent_end = 0u;
        c->current_timeout = 0u;
        c->snd_next_ack = 0u;
        c->snd_next_be = 0u;
        c->if_state = (uint8_t)TPP_LINK_IF_IDLE;
        c->if_slot_or_call = 0u;
        c->if_seq = 0u;
        c->if_retries = 0u;
        c->if_sends = 0u;
        if (TPP_LINK_STREAMING) {
            c->spare[0] = 0u; /* the kind of a message built from a call entry */
        }
        c->flags = (uint8_t)(c->flags & (uint8_t)~tx_bits);
    }
    for (i = 0u; i <= (uint32_t)l->kept.tx_slots; i++) {
        tpp_link_tx_slot *s = tpp_link_txs(l, i);
        if (s->state != (uint8_t)TPP_LINK_TS_FREE && s->on_result != NULL) {
            s->state = (uint8_t)TPP_LINK_TS_FAILED; /* only an acknowledged publish has one; the message layer reports it and frees the slot */
        } else {
            memset(s, 0, sizeof *s);
        }
    }
    l->session.can_send = 0u;
    return TPP_LINK_OK;
}
