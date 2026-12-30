// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_util.c
 * Channel send, part five: the retransmission policy and the BUSY delay (spec.md
 * sections 6.4 and 6.6), the packet size of a new message, the start of a transfer, and
 * the earliest sender timer.
 * @ingroup link_channel */
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/layout.h"

int32_t tpp_link_chtx_policy(const tpp_link *l, uint32_t *timeout_ms, uint32_t *retries,
                             uint32_t *cap_ms) {
    const tpp_link_kept *k = &l->kept;
    int both = tpp_link_both_reliable(l);
    uint32_t timeout =
        both ? (uint32_t)TPP_LINK_DEF_ACK_MS_RELIABLE : (uint32_t)TPP_LINK_DEF_ACK_MS;
    uint32_t cap =
        both ? (uint32_t)TPP_LINK_CAP_ACK_MS_RELIABLE : (uint32_t)TPP_LINK_CAP_ACK_MS;
    uint32_t tries =
        both ? (uint32_t)TPP_LINK_DEF_RETRIES_RELIABLE : (uint32_t)TPP_LINK_DEF_RETRIES;
    if (k->ack_timeout_ms != 0u) {
        timeout = k->ack_timeout_ms; /* a configured timeout is kept, so the cap is never
                                        below it */
    }
    if (k->retries != 0u) {
        tries = k->retries;
    }
    *timeout_ms = timeout;
    *retries = tries;
    *cap_ms = cap > timeout ? cap : timeout;
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_busy_delay(uint32_t sends, uint32_t *delay_ms) {
    uint32_t d = (uint32_t)TPP_LINK_BUSY_FIRST_MS;
    uint32_t i;
    for (i = 1u; i < sends && d < (uint32_t)TPP_LINK_BUSY_CAP_MS; i++) {
        d *= 2u;
    }
    *delay_ms = d > (uint32_t)TPP_LINK_BUSY_CAP_MS ? (uint32_t)TPP_LINK_BUSY_CAP_MS : d;
    return TPP_LINK_OK;
}

int32_t tpp_link_chtx_packet_size(const tpp_link *l, uint32_t *size) {
    uint32_t usable = l->session.mtu;
    const uint32_t tf = l->kept.transport_flags;
    if ((tf & (uint32_t)TPP_LINK_T_BOUNDARIES) != 0u &&
        (tf & (uint32_t)(TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED)) !=
            (uint32_t)(TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED)) {
        usable -= (uint32_t)
            TPP_LINK_CRC_BYTES; /* a datagram unit holds the packet and the trailer */
    }
    if (l->session.peer_max_packet != 0u && l->session.peer_max_packet < usable) {
        usable =
            l->session
                .peer_max_packet; /* known from the peer's HELLO, frozen at ESTABLISHED */
    }
    *size = usable;
    return TPP_LINK_OK;
}

void tpp_link_chtx_begin(tpp_link *l, tpp_link_channel *c) {
    uint32_t timeout = 0u;
    uint32_t retries = 0u;
    uint32_t cap = 0u;
    (void)tpp_link_chtx_policy(l, &timeout, &retries, &cap);
    c->if_seq = c->snd_next_ack;
    c->snd_next_ack = (uint8_t)(c->snd_next_ack + 1u);
    c->if_retries = 0u;
    c->current_timeout = (uint16_t)timeout;
    c->acked_offset = 0u;
    c->next_offset = 0u;
    c->sent_end = 0u;
    c->flags =
        (uint8_t)(c->flags & (uint8_t)~(TPP_LINK_CF_TIMER | TPP_LINK_CF_FRAGMENTED |
                                        TPP_LINK_CF_RETX));
    c->if_state = (uint8_t)TPP_LINK_IF_SENDING;
}

int32_t tpp_link_chtx_deadline(const tpp_link *l, uint32_t *when) {
    uint32_t i;
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    for (i = 0u; i < l->kept.channels; i++) {
        const tpp_link_channel *c = tpp_link_chan_c(l, i);
        if ((c->flags & TPP_LINK_CF_TIMER) != 0u &&
            (rc != TPP_LINK_OK || (uint32_t)(*when - c->timer) - 1u < 0x7FFFFFFFu)) {
            *when = c->timer;
            rc = TPP_LINK_OK;
        }
    }
    return rc;
}
