/**
 * @file messages.h
 * Messages (spec.md section 7): the admission checks of section 5.4, the delivery of each kind (7.3), the sending of publishes,
 * and the report of finished own messages. Calls proper are in calls_out.h (caller) and calls_in.h (callee).
 * A stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_MESSAGES_H_
#define TPP_LINK_CORE_MESSAGES_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/chan_rx.h"
#include "tpp/link/core/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Maps a final ACK status (spec.md section 7.5) to the call status of the caller; *rpc is a TPP_LINK_STATUS_* value or 0 for OK. */
int32_t tpp_link_msg_status(uint32_t ack_status, uint32_t *rpc);

/**
 * Admission of a first fragment or whole message (spec.md section 5.4 steps 2 to 8): ACKREQ rules, state, kind, header, size, id,
 * call entry. h is filled with the parsed header. *status is the final ACK status to answer now (OK: admitted). A silent drop
 * (PROTOCOL, BAD_FRAGMENT) is counted and returned as INVALID_ARGUMENT.
 */
int32_t tpp_link_msg_admit(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h, uint32_t *status);

/**
 * Completion (spec.md section 7.3): delivers a PUBLISH to on_message, a REQUEST to the callee, a REPLY to the caller, a CANCEL to the
 * callee, or a channel 0 opcode to the control module; *status is the final ACK status, the application's own answer included.
 */
int32_t tpp_link_msg_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status);

/** Checks and queues a publish (state, channel, flags, id, codec, size), then hands it to the transmit slots. */
int32_t tpp_link_msg_publish(tpp_link *l, const tpp_link_publish_args *a);

/** Reports a finished own message: on_result of a publish, the call tables for a REQUEST, REPLY or CANCEL; raises CAN_SEND when a slot or the channel is free again. */
int32_t tpp_link_msg_tx_done(tpp_link *l, const tpp_link_tx_done *d);

/** A session loss: completes every own message in flight and every open call with UNAVAILABLE (no event; the session raises LOST). */
int32_t tpp_link_msg_fail_all(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_MESSAGES_H_ */
