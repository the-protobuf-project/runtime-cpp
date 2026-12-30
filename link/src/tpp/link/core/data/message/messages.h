// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/message/messages.h
 * Messages (spec.md section 7): step 8 of the admission of section 5.4, the delivery of
 * each kind (7.3), the sending of publishes, and the report of finished own messages.
 * Calls proper are in calls_out.h (caller) and calls_in.h (callee); REQUEST, REPLY and
 * CANCEL are handed to them. Implemented in messages.c (sending) and messages_rx.c
 * (receiving). The channel tests replace both with a fake.
 * @ingroup link_message */
#ifndef TPP_LINK_CORE_MESSAGES_H_
#define TPP_LINK_CORE_MESSAGES_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** True when id is usable: 32..31+m, with m the agreed count of names (spec.md
 * section 9.3); 0 and the reserved ranges are not. @param l the link @param id the method
 * or topic id @return 1 when it is usable, else 0 */
static inline int tpp_link_msg_id_usable(const tpp_link *l, uint32_t id) {
    return id >= (uint32_t)TPP_LINK_FIRST_ID &&
           id - (uint32_t)TPP_LINK_FIRST_ID < (uint32_t)l->session.agreed_m;
}

/**
 * The local rejections that a publish and a call share, first of the order of spec.md
 * section 6.7: NOT_OPEN (state not OPEN), UNKNOWN_ID (id outside 32..31+m), TOO_LARGE
 * (payload_len above min(peer max_message, own transmit slot size)), NO_CODEC (a
 * non-empty payload with no codec to send with, section 9.2); OK when none applies. It
 * only reads the session. The argument checks come before it and WOULD_BLOCK after.
 * @param l the link @param id the method or topic id @param payload_len the bytes of the
 * payload @return TPP_LINK_OK, or an error code as above
 */
static inline int32_t tpp_link_msg_check(const tpp_link *l, uint32_t id,
                                         uint32_t payload_len) {
    uint32_t limit = (uint32_t)l->kept.max_message; /* the size of a transmit slot */
    if (l->session.state != (uint8_t)TPP_LINK_STATE_OPEN) {
        return TPP_LINK_E_NOT_OPEN;
    }
    if (!tpp_link_msg_id_usable(l, id)) {
        return TPP_LINK_E_UNKNOWN_ID;
    }
    if (l->session.peer_max_message != 0u &&
        (uint32_t)l->session.peer_max_message < limit) {
        limit = l->session.peer_max_message;
    }
    if (payload_len > limit) {
        return TPP_LINK_E_TOO_LARGE;
    }
    return (l->session.tx_codec < 0 && payload_len > 0u) ? TPP_LINK_E_NO_CODEC
                                                         : TPP_LINK_OK;
}

/** Maps a final ACK status 0..15 (spec.md section 7.5) to the call status of the caller;
 * *rpc is a TPP_LINK_STATUS_* value or 0 for OK (8..15: INTERNAL). INVALID_ARGUMENT, with
 * *rpc INTERNAL, above 15 or for a NULL rpc. @param ack_status the final ACK status
 * @param rpc receives the call status @return TPP_LINK_OK, or INVALID_ARGUMENT */
int32_t tpp_link_msg_status(uint32_t ack_status, uint32_t *rpc);

/**
 * Step 8 of spec.md section 5.4 for a first fragment or whole message on channels 1..15
 * (steps 2 to 7 ran before, in rx_admit.c): a PUBLISH or REQUEST with an id
 * outside 32..31+m is answered UNKNOWN_ID; a REQUEST then asks the callee for its entry
 * (call_id open: MALFORMED, no free entry: BUSY, else reserved at once). h is the parsed
 * header. *status is the final ACK status to answer now (OK: admitted); the return value
 * is OK, or what the calls module returned (the receive pipeline then answers
 * UNSUPPORTED). @param l the link @param p the packet @param h the parsed header
 * @param status receives the final ACK status to answer now @return TPP_LINK_OK,
 * INVALID_ARGUMENT for NULL, or what the calls or streams module returned
 */
int32_t tpp_link_msg_admit(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h,
                           uint32_t *status);

/**
 * Completion (spec.md section 7.3) on channels 1..15: delivers a PUBLISH to on_message
 * (its result is the final status: no handler NO_HANDLER, BUSY, a result Link cannot use
 * MALFORMED and HANDLER_BAD_RESULT), a REQUEST to the callee (its Reserved entry), a
 * REPLY to the caller and a CANCEL to the callee. A REPLY and a CANCEL are always
 * answered OK, also when no call matches (dropped). *status is the final ACK status; a
 * negative return makes the pipeline answer UNSUPPORTED. @param l the link @param m the
 * complete message @param status receives the final ACK status @return TPP_LINK_OK, or a
 * negative error code
 */
int32_t tpp_link_msg_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status);

/**
 * Local checks of a publish after the argument checks of api_msg.c, in the order of
 * spec.md section 6.7: NOT_OPEN (state not OPEN), UNKNOWN_ID (id outside 32..31+m),
 * TOO_LARGE (above min(peer max_message, own slot size)), NO_CODEC (non-empty payload, no
 * codec), then the transmit slot: WOULD_BLOCK is counted and sets the CAN_SEND flag
 * (chan_tx.c). The payload is copied; on_result and user are kept for an acknowledged
 * publish only. @param l the link @param a the publish @return TPP_LINK_OK, or an error
 * code as above
 */
int32_t tpp_link_msg_publish(tpp_link *l, const tpp_link_publish_args *a);

/**
 * Reports a finished own message: on_result of an acknowledged publish with the call
 * status of tpp_link_msg_status, caller_acked for a REQUEST or CANCEL, callee_replied for
 * a REPLY. Raises nothing: CAN_SEND follows from tpp_link_tx_report (report.h), after
 * this. @param l the link @param d the end of the message @return TPP_LINK_OK,
 * INVALID_ARGUMENT, or what the calls or streams module returned
 */
int32_t tpp_link_msg_tx_done(tpp_link *l, const tpp_link_tx_done *d);

/** A session loss, after tpp_link_chtx_clear: completes every acknowledged publish kept
 * in a transmit slot (TPP_LINK_TS_FAILED) with UNAVAILABLE and frees it (no event; the
 * session raises LOST). The open calls are cleared by calls_out and calls_in. @param l
 * the link @return TPP_LINK_OK */
int32_t tpp_link_msg_fail_all(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_MESSAGES_H_ */
