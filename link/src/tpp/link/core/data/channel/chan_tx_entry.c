// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_entry.c
 * Channel send, part six: dropping a message of streaming that is built from a call entry
 * (the END and RGRANT of an issued call, the GRANT of a served call: they need no
 * transmit slot and take the channel's in-flight position like a CANCEL, spec.md
 * sections 7.4 and 7.7; chan_tx.c queues them, tpp_link_chtx_queue_entry). The kind of
 * the one in flight is in spare[0] of the channel (0 for a CANCEL); a stream kind keeps
 * its call id in sent_end and its limit in spare[1] from its first packet on
 * (strm_flush.c), so that a retransmission needs no entry and is the same bytes. With
 * TPP_LINK_STREAMING 0 this file is empty.
 * @ingroup link_channel */
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/layout.h"

#if TPP_LINK_STREAMING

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
    untaken = c->if_state == TPP_LINK_IF_SENDING &&
              (c->flags & (uint8_t)(TPP_LINK_CF_TIMER | TPP_LINK_CF_RETX)) == 0u;
    if (!untaken && c->if_state != TPP_LINK_IF_BUSY_WAIT) {
        return TPP_LINK_E_BAD_STATE; /* a packet was taken: the message goes on until its
                                        final ACK */
    }
    if (untaken) {
        c->snd_next_ack =
            (uint8_t)(c->snd_next_ack - 1u); /* never taken: its seq goes back (spec.md
                                                section 5.2); a BUSY resend holds none */
    }
    c->if_state = (uint8_t)TPP_LINK_IF_IDLE;
    c->sent_end = 0u;
    c->spare[0] = 0u;
    c->flags =
        (uint8_t)(c->flags & (uint8_t)~(TPP_LINK_CF_CANCEL_IN_FLIGHT | TPP_LINK_CF_TIMER |
                                        TPP_LINK_CF_FRAGMENTED | TPP_LINK_CF_RETX));
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_STREAMING */
