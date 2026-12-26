/**
 * @file calls_in.h
 * Callee side of a call (spec.md sections 7.3 and 7.4, state machine 14.5): the table of served calls, handler delivery,
 * reply, cancel and the callee deadline. A stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_CALLS_IN_H_
#define TPP_LINK_CORE_CALLS_IN_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/chan_rx.h"
#include "tpp/link/core/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Admission of a REQUEST (spec.md section 5.4 step 8): call_id already open is MALFORMED, no free entry is BUSY; else the entry is reserved; *entry is its index. */
int32_t tpp_link_callee_admit(tpp_link *l, uint32_t channel, const tpp_link_msg_head *h, uint32_t *entry, uint32_t *status);

/** Completion of a REQUEST: the entry becomes Handling, the deadline starts, on_request runs; *status is the final ACK status (the handler result mapped). */
int32_t tpp_link_callee_deliver(tpp_link *l, uint32_t entry, const tpp_link_rx_msg *m, uint32_t *status);

/** Answers a served call (tpp_link_reply): accepts the REPLY into a transmit slot and moves the entry to Replying; NOT_FOUND when freed or answered. */
int32_t tpp_link_callee_reply(tpp_link *l, uint32_t call_id, int32_t status, const uint8_t *payload, uint32_t len);

/** A CANCEL arrived: a Handling call is freed and EV_CALL_CANCELLED raised; a Replying or unknown one has no effect. */
int32_t tpp_link_callee_cancel(tpp_link *l, uint32_t call_id);

/** The final ACK of a REPLY arrived (or its ninth BUSY): frees the entry. */
int32_t tpp_link_callee_replied(tpp_link *l, const tpp_link_tx_done *d);

/** Frees a Reserved entry whose REQUEST was answered with an error or whose reassembly slot timed out. */
int32_t tpp_link_callee_release(tpp_link *l, uint32_t entry);

/** Frees Handling calls whose deadline passed, raising EV_CALL_EXPIRED, and counts calls_expired. */
int32_t tpp_link_callee_expire(tpp_link *l);

/** The earliest served-call deadline, in wrapping milliseconds; NOT_FOUND when none runs. */
int32_t tpp_link_callee_deadline(const tpp_link *l, uint32_t *when);

/** Frees every entry (a session loss); a Handling call is reported to the handler as cancelled. */
int32_t tpp_link_callee_clear(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CALLS_IN_H_ */
