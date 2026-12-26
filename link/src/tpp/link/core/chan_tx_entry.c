/**
 * @file chan_tx_entry.c
 * Channel send, part six: the messages built from a call entry, which need no transmit slot and take the channel's in-flight position (spec.md
 * sections 7.4 and 7.7): the CANCEL of an issued call, the END and RGRANT of an issued call and the GRANT of a served call. The kind of the one in
 * flight is in spare[0] of the channel (0 for a CANCEL); a stream kind keeps its call id in sent_end and its limit in spare[1] from its first
 * packet on (strm_flush.c), so that a retransmission needs no entry and is the same bytes.
 */
#include "tpp/link/core/chan_tx_int.h"
#include "tpp/link/core/layout.h"

int32_t tpp_link_chtx_queue_entry(tpp_link *l, uint32_t channel, uint32_t kind, uint32_t index) {
    tpp_link_channel *c;
    if (channel == 0u || channel >= l->kept.channels || index >= (uint32_t)l->kept.max_calls) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, channel);
    if (c->if_state != TPP_LINK_IF_IDLE) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    c->if_slot_or_call = (uint8_t)index;
    c->if_sends = 1u;
    tpp_link_chtx_begin(l, c);
    c->flags = (uint8_t)(c->flags | TPP_LINK_CF_CANCEL_IN_FLIGHT);
    c->spare[0] = kind == (uint32_t)TPP_LINK_KIND_CANCEL ? 0u : (uint8_t)kind;
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_queue_cancel(tpp_link *l, uint32_t channel, uint32_t call_index) {
    return tpp_link_chtx_queue_entry(l, channel, (uint32_t)TPP_LINK_KIND_CANCEL, call_index);
}

int32_t tpp_link_chtx_drop_entry(tpp_link *l, uint32_t channel) {
    tpp_link_channel *c;
    int untaken;
    if (channel == 0u || channel >= l->kept.channels) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = tpp_link_chan(l, channel);
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) == 0u || c->spare[0] == 0u) {
        return TPP_LINK_E_NOT_FOUND; /* none, or a CANCEL: it is never dropped */
    }
    untaken = c->if_state == TPP_LINK_IF_SENDING && (c->flags & (uint8_t)(TPP_LINK_CF_TIMER | TPP_LINK_CF_RETX)) == 0u;
    if (!untaken && c->if_state != TPP_LINK_IF_BUSY_WAIT) {
        return TPP_LINK_E_BAD_STATE; /* a packet was taken: the message goes on until its final ACK */
    }
    if (untaken) {
        c->snd_next_ack = (uint8_t)(c->snd_next_ack - 1u); /* never taken: its seq goes back (spec.md section 5.2); a BUSY resend holds none */
    }
    c->if_state = (uint8_t)TPP_LINK_IF_IDLE;
    c->sent_end = 0u;
    c->spare[0] = 0u;
    c->flags = (uint8_t)(c->flags & (uint8_t)~(TPP_LINK_CF_CANCEL_IN_FLIGHT | TPP_LINK_CF_TIMER | TPP_LINK_CF_FRAGMENTED | TPP_LINK_CF_RETX));
    return TPP_LINK_OK;
}
