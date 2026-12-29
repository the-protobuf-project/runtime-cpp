// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/data/channel/chan_tx.h
 * Channel send: transmit slots, the acknowledged message in flight (spec.md section 14.2), progress and final ACKs at the sender
 * (section 6.3), retransmission timers (section 6.4), BUSY resends (section 6.6) and the packet that each channel offers next
 * (section 6.1). It never calls upward: a finished message is reported through tpp_link_tx_done to the pipeline (report.h).
 * @ingroup link_channel */
#ifndef TPP_LINK_CORE_CHAN_TX_H_
#define TPP_LINK_CORE_CHAN_TX_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A message to be sent. payload is copied into a transmit slot (channel 0: its own 64-byte slot). */
typedef struct tpp_link_tx_req {
    const uint8_t *payload;            /* copied */
    void *user;                        /* kept for on_result */
    tpp_link_result_fn on_result;      /* kept; may be NULL */
    uint32_t payload_len;              /* bytes at payload */
    uint16_t id, call_id;              /* message header fields */
    uint8_t channel, kind, ackreq;     /* kind: TPP_LINK_KIND_* or TPP_LINK_OP_* */
    uint8_t status, call_index;        /* REPLY status; index of the issued call this REQUEST belongs to */
} tpp_link_tx_req;

/** The end of one own message: its final ACK status and what was kept with it, to be reported by the pipeline. */
typedef struct tpp_link_tx_done {
    void *user;                        /* from the request */
    tpp_link_result_fn on_result;      /* from the request */
    uint16_t id, call_id;              /* from the request */
    uint8_t channel, kind, ackreq;     /* from the request */
    uint8_t status, call_index;        /* final ACK status 0..15; call_index from the request */
    uint8_t cancel;                    /* 1 when the message was a CANCEL built from a call entry */
} tpp_link_tx_done;

/**
 * Accepts a message into a transmit slot and gives it the next seq of its space. WOULD_BLOCK (counted, and the CAN_SEND flag is set) when the
 * channel has an acknowledged message in flight (a message in BusyWait or a call cancelled with its CANCEL not yet taken included) or no
 * slot is free; TOO_LARGE above min(peer max_message, own slot size) or 64 on channel 0. *slot is the slot used.
 */
int32_t tpp_link_chtx_queue(tpp_link *l, const tpp_link_tx_req *r, uint32_t *slot);

/**
 * Queues the CANCEL of issued call call_index on channel (built from the call entry when it is taken); it needs no slot and takes the
 * in-flight position of the channel (spec.md section 7.4). WOULD_BLOCK, not counted, while the channel has an acknowledged message in
 * flight: the caller asks again when the message layer is told that the channel is free.
 */
int32_t tpp_link_chtx_queue_cancel(tpp_link *l, uint32_t channel, uint32_t call_index);

#if TPP_LINK_STREAMING

/**
 * Like tpp_link_chtx_queue_cancel for the other messages built from a call entry (spec.md section 7.7): kind TPP_LINK_KIND_END or RGRANT of issued call
 * index, or GRANT of served call index (the CANCEL is queue_cancel). No slot; it takes the in-flight position when it is free (WOULD_BLOCK, not counted, when it is not). The call id
 * and, for a grant, the limit are read from the entry when the first packet is taken and kept in the channel for the retransmissions.
 */
int32_t tpp_link_chtx_queue_entry(tpp_link *l, uint32_t channel, uint32_t kind, uint32_t index);

/**
 * Drops the message built from a call entry that channel holds, when no packet of it was taken or it waits for a BUSY resend (its seq is given back
 * in the first case); BAD_STATE when it is in flight, NOT_FOUND when the channel holds no such message.
 */
int32_t tpp_link_chtx_drop_entry(tpp_link *l, uint32_t channel);

#else

/** Built out: no message of streaming is held. */
static inline int32_t tpp_link_chtx_drop_entry(tpp_link *l, uint32_t channel) { (void)l; (void)channel; return TPP_LINK_E_NOT_FOUND; }

#endif

/** The packet size S of a new message: min(usable unit size, peer max_packet), read when its first packet is made (spec.md section 4.2); scheduler.c answers the same. */
int32_t tpp_link_chtx_packet_size(const tpp_link *l, uint32_t *size);

/** Drops a message that is queued and not yet taken (a call cancelled before its REQUEST was sent) and frees its slot. */
int32_t tpp_link_chtx_drop(tpp_link *l, uint32_t slot);

/**
 * Builds the next DATA packet of the lowest-numbered channel that has one ready (spec.md section 5.5, item 4): a due retransmission,
 * the best-effort message, then the first pass of the acknowledged one, within the fragment window. The packet is written before
 * framing; arms the retransmission timer; frees a best-effort slot with its last packet. NOT_FOUND when nothing is ready.
 */
int32_t tpp_link_chtx_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len);

/**
 * Handles an ACK packet (spec.md section 6.3). A final ACK that completes the message fills *done and returns OK; a progress ACK
 * or a BUSY (the slot is kept, the BUSY timer started) returns NOT_FOUND with nothing to report. Drops are counted.
 */
int32_t tpp_link_chtx_on_ack(tpp_link *l, const tpp_link_pkt *ack, tpp_link_tx_done *done);

/**
 * Runs the timer of channel if due: retransmit from the acked offset with a doubled timeout, resend after BUSY as a new message, or
 * (retries used up) ask for the session loss with TPP_LINK_LOST_RETRIES. A message that ended is reported in *done (else NOT_FOUND).
 */
int32_t tpp_link_chtx_on_timer(tpp_link *l, uint32_t channel, tpp_link_tx_done *done);

/** The earliest retransmission or BUSY timer, in wrapping milliseconds; NOT_FOUND when none runs. */
int32_t tpp_link_chtx_deadline(const tpp_link *l, uint32_t *when);

/** True (OK) when the channel has no acknowledged message in flight, no cancelled call of the channel is waiting for its CANCEL, and a slot is free; WOULD_BLOCK otherwise. */
int32_t tpp_link_chtx_can_send(const tpp_link *l, uint32_t channel);

/** After a slot or the in-flight position of channel became free: raises CAN_SEND (no argument) once when a send call answered WOULD_BLOCK since the last one (spec.md section 6.7). */
int32_t tpp_link_chtx_notify(tpp_link *l, uint32_t channel);

/** Frees every slot and clears every sender state and the CAN_SEND flag; reports nothing. A slot that still owes a result (an acknowledged publish) stays taken as TPP_LINK_TS_FAILED, for the message layer to report and free. */
int32_t tpp_link_chtx_clear(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CHAN_TX_H_ */
