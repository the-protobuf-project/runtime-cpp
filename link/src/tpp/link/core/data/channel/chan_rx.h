// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/channel/chan_rx.h
 * Channel receive: the sequence rules of spec.md section 5.2, the receive slots and
 * reassembly of section 6.2, and the pending ACKs of section 5.3. It never calls the
 * message layer: the receive pipeline (receive.h) asks it for a verdict, then runs
 * admission and delivery (messages.h) and tells it the final status.
 * @ingroup link_channel */
#ifndef TPP_LINK_CORE_CHAN_RX_H_
#define TPP_LINK_CORE_CHAN_RX_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Verdict of the sequence rules (spec.md section 5.2): process the packet, a repeat of
 * the finished message, or a stale copy. */
enum {
    TPP_LINK_SEQ_NEW = 0,    /**< process the packet */
    TPP_LINK_SEQ_REPEAT = 1, /**< a repeat of the finished message */
    TPP_LINK_SEQ_STALE = 2   /**< a stale copy */
};

/** Outcome of a fragment (spec.md section 6.2 table): stored, message complete, dropped
 * (counted), or answer final ACK BUSY. */
enum {
    TPP_LINK_FR_STORED = 0,   /**< stored, the message not yet complete */
    TPP_LINK_FR_COMPLETE = 1, /**< the message is complete */
    TPP_LINK_FR_DROPPED = 2,  /**< dropped (counted) */
    TPP_LINK_FR_BUSY = 3      /**< answer final ACK BUSY */
};

/** One complete message handed from reassembly (or from a whole packet) to the message
 * layer. */
typedef struct tpp_link_rx_msg {
    const uint8_t *payload; /**< the whole payload; valid until the callback returns */
    uint32_t payload_len;   /**< bytes at payload */
    tpp_link_msg_head head; /**< the parsed message header */
    uint8_t channel;        /**< the channel of the message */
    uint8_t ackreq;         /**< 1 for an acknowledged message, else 0 */
    uint8_t seq;            /**< the seq of the message */
    uint8_t slot;           /**< reassembly slot holding the payload, 0 for none */
} tpp_link_rx_msg;

/**
 * Applies the sequence rules to a DATA packet. Best effort (whole or first fragment): the
 * stale window against last_be. Acknowledged: d = seq - expected; d = 0 NEW, d = 255
 * REPEAT (marks the final ACK pending, or STALE if none finished), the rest STALE
 * (counted as STALE_SEQ, so is a REPEAT). A continuation fragment of a best-effort
 * message is not checked here. Sets *verdict to a TPP_LINK_SEQ_* value. Changes no state
 * but the pending ACK of a REPEAT: a new best-effort seq is committed by
 * tpp_link_chrx_accept, because the BAD_FRAGMENT drop of spec.md section 5.4 step 6
 * touches no sequence state. @param l the link @param p the DATA packet @param verdict
 * receives the verdict @return TPP_LINK_OK, or INVALID_ARGUMENT for NULL
 */
int32_t tpp_link_chrx_seq(tpp_link *l, const tpp_link_pkt *p, uint32_t *verdict);

/** Commits the best-effort seq of a whole packet or first fragment that the sequence
 * rules called NEW: last_be = seq, and the best-effort slot of the channel is freed (the
 * sender has moved on). @param l the link @param p the packet @return TPP_LINK_OK, or
 * INVALID_ARGUMENT for NULL */
int32_t tpp_link_chrx_accept(tpp_link *l, const tpp_link_pkt *p);

/** The reassembly slot that matches channel, ACKREQ and seq (spec.md section 6.2); its
 * index (0 is channel 0's), or NOT_FOUND. @param l the link @param channel the channel of
 * the message @param ackreq 1 for an acknowledged message, else 0 @param seq the seq of
 * the message @return the index of the slot, or NOT_FOUND */
int32_t tpp_link_chrx_find(const tpp_link *l, uint32_t channel, uint32_t ackreq,
                           uint32_t seq);

/** Records the final status of the current acknowledged message of channel: last_status,
 * finished, expected + 1, final ACK pending. @param l the link @param channel the channel
 * @param status the final status of the message @return TPP_LINK_OK, or INVALID_ARGUMENT
 * for a channel out of range */
int32_t tpp_link_chrx_done(tpp_link *l, uint32_t channel, uint32_t status);

/**
 * Handles a FRAG packet that passed the sequence rules, by the table of spec.md
 * section 6.2: takes a slot at offset 0 (after the admission checks), copies at
 * next_offset, counts duplicates and gaps, marks progress ACKs. h is the parsed header of
 * a first fragment (else NULL). *outcome is a TPP_LINK_FR_* value; on COMPLETE, *msg
 * describes the message in its slot. @param l the link @param p the FRAG packet @param h
 * the header of a first fragment, or NULL @param outcome receives the outcome @param msg
 * receives the message on COMPLETE @return TPP_LINK_OK, or INVALID_ARGUMENT for a bad
 * argument or a malformed first fragment
 */
int32_t tpp_link_chrx_fragment(tpp_link *l, const tpp_link_pkt *p,
                               const tpp_link_msg_head *h, uint32_t *outcome,
                               tpp_link_rx_msg *msg);

/** Frees reassembly slot i (after delivery, a whole current message of its key, or a gap
 * of a best-effort message); a REQUEST that is still only Reserved at the callee loses
 * its entry. @param l the link @param slot the index of the slot @return TPP_LINK_OK, or
 * INVALID_ARGUMENT for a slot out of range */
int32_t tpp_link_chrx_free(tpp_link *l, uint32_t slot);

/** Frees the slots whose reassembly timer expired (silent; the timer does not consume the
 * seq). @param l the link @return TPP_LINK_OK when a slot was freed, else NOT_FOUND */
int32_t tpp_link_chrx_expire(tpp_link *l);

/** Builds the pending ACK to send next: lowest channel first, final before progress, the
 * absent-channel answer by its channel. NOT_FOUND if none. @param l the link @param ack
 * receives the ACK packet @return TPP_LINK_OK, or NOT_FOUND */
int32_t tpp_link_chrx_next_ack(tpp_link *l, tpp_link_pkt *ack);

/** Marks the global answer UNSUPPORTED for DATA with ACKREQ on a channel this side does
 * not have (spec.md section 5.1). @param l the link @param channel the channel this side
 * does not have @param seq the seq of the packet @return TPP_LINK_OK */
int32_t tpp_link_chrx_absent(tpp_link *l, uint32_t channel, uint32_t seq);

/** The earliest reassembly timer, in wrapping milliseconds; NOT_FOUND when no slot is
 * filling. @param l the link @param when receives the deadline @return TPP_LINK_OK, or
 * NOT_FOUND */
int32_t tpp_link_chrx_deadline(const tpp_link *l, uint32_t *when);

/** Clears every receive sequence state, slot and pending ACK (a new session, spec.md
 * section 8.7); the callee table is cleared by calls_in. @param l the link @return
 * TPP_LINK_OK */
int32_t tpp_link_chrx_clear(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CHAN_RX_H_ */
