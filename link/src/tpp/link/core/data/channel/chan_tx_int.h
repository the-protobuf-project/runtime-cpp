// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_tx_int.h
 * Internal to the channel send module: what chan_tx.c, chan_tx_build.c and chan_tx_ack.c
 * share (starting a transfer, the retransmission policy, how a message is cut into
 * packets, the deadline field a REQUEST keeps). Nothing outside chan_tx*.c includes it.
 * @ingroup link_channel */
#ifndef TPP_LINK_CORE_CHAN_TX_INT_H_
#define TPP_LINK_CORE_CHAN_TX_INT_H_

#include <stdint.h>

#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The deadline field of the first packet of a REQUEST kept in its transmit slot (low 16
 * bits in next_offset, the rest in status). @param s the transmit slot @return the
 * deadline field */
static inline uint32_t tpp_link_txs_deadline(const tpp_link_tx_slot *s) {
    return ((uint32_t)s->status << 16) | (uint32_t)s->next_offset;
}

/** Keeps the deadline field d (1..2097151) of the first packet of a REQUEST in its
 * transmit slot. @param s the transmit slot @param d the deadline field */
static inline void tpp_link_txs_set_deadline(tpp_link_tx_slot *s, uint32_t d) {
    s->next_offset = (uint16_t)(d & 0xFFFFu);
    s->status = (uint8_t)(d >> 16);
}

/** The kind of the message built from a call entry that channel c has in flight: END,
 * GRANT or RGRANT, 0 for a CANCEL; always 0 with streaming built out. @param c the
 * channel @return the kind, or 0 */
static inline uint8_t tpp_link_chtx_entry_kind(const tpp_link_channel *c) {
    return TPP_LINK_STREAMING ? c->spare[0] : (uint8_t)0u;
}

/** The message a channel is sending, as the packet builder needs it. */
typedef struct tpp_link_chtx_msg {
    tpp_link_msg_head head; /**< the message header; used when has_head */
    const uint8_t *data;    /**< the payload */
    uint32_t length;        /**< payload bytes */
    uint32_t head_size;     /**< header bytes (0 on channel 0) */
    uint8_t kind;           /**< message kind or opcode */
    uint8_t has_head;       /**< 1 when the packet carries a message header */
} tpp_link_chtx_msg;

/** Fills m from transmit slot idx (a REQUEST with the deadline field of its first packet;
 * channel 0 has no message header). @param l the link @param idx the index of the
 * transmit slot @param m receives the message */
void tpp_link_chtx_load_slot(tpp_link *l, uint32_t idx, tpp_link_chtx_msg *m);

/**
 * Fills m from the message built from a call entry that channel c has in flight (a
 * CANCEL, or an END, GRANT or RGRANT: the first packet of those reads the entry,
 * strm_flush.c, the others use what the channel kept); 0 when the entry is not there.
 * @param l the link @param c the channel @param m receives the message @return 1 when m
 * is filled, else 0
 */
int tpp_link_chtx_load_entry(tpp_link *l, tpp_link_channel *c, tpp_link_chtx_msg *m);

/** Writes the packet of m at payload offset into out (cap bytes); *len is its size, *n
 * the payload bytes it carries, *frag 1 for a fragment. NOT_FOUND when it cannot be
 * written. @param m the message @param channel the channel @param seq the seq of the
 * packet @param ackreq 1 for an acknowledged message, else 0 @param size the packet size
 * @param offset the payload offset of the packet @param out where the packet is written
 * @param cap the bytes at out @param len receives the size of the packet @param n
 * receives the payload bytes it carries @param frag receives 1 for a fragment, else 0
 * @return TPP_LINK_OK, or NOT_FOUND */
int32_t tpp_link_chtx_emit(const tpp_link_chtx_msg *m, uint32_t channel, uint32_t seq,
                           uint32_t ackreq, uint32_t size, uint32_t offset, uint8_t *out,
                           uint32_t cap, uint32_t *len, uint32_t *n, uint32_t *frag);

/** Resolves the first retransmission timeout, the retries and the cap of timeouts (the
 * one place; tpp_link_timers_ack_policy calls it). @param l the link @param timeout_ms
 * receives the first retransmission timeout @param retries receives the retries
 * @param cap_ms receives the cap of timeouts @return TPP_LINK_OK */
int32_t tpp_link_chtx_policy(const tpp_link *l, uint32_t *timeout_ms, uint32_t *retries,
                             uint32_t *cap_ms);

/** The BUSY resend delay after send number sends (the one place;
 * tpp_link_timers_busy_delay calls it). @param sends the number of the send
 * @param delay_ms receives the delay @return TPP_LINK_OK */
int32_t tpp_link_chtx_busy_delay(uint32_t sends, uint32_t *delay_ms);

/** Starts the transfer of the message that channel c holds in if_slot_or_call and
 * if_sends: next seq, offsets zero, retries zero, first timeout, state Sending. @param l
 * the link @param c the channel */
void tpp_link_chtx_begin(tpp_link *l, tpp_link_channel *c);

/** The message header size of h in bytes (spec.md section 7.1); 0 for a kind above
 * CANCEL. @param h the message header @return the size in bytes */
uint32_t tpp_link_chtx_head_size(const tpp_link_msg_head *h);

/**
 * How the packet at payload offset offset of a message of length payload bytes is cut
 * (spec.md section 6.1) for packet size size and a message header of head bytes: *n is
 * the payload bytes it carries and *frag 1 when it is a fragment. INVALID_ARGUMENT when
 * not even one byte fits (cannot happen for size >= 20). @param size the packet size
 * @param head the bytes of the message header @param length the payload bytes of the
 * message @param offset the payload offset of the packet @param n receives the payload
 * bytes the packet carries @param frag receives 1 for a fragment, else 0 @return
 * TPP_LINK_OK, or INVALID_ARGUMENT
 */
int32_t tpp_link_chtx_cut(uint32_t size, uint32_t head, uint32_t length, uint32_t offset,
                          uint32_t *n, uint32_t *frag);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CHAN_TX_INT_H_ */
