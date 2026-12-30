// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_in.h
 * Callee side of a call (spec.md sections 7.3 and 7.4, state machine 14.5): the table of
 * served calls, handler delivery, reply, cancel and the callee deadline. An entry is
 * Reserved (REQUEST admitted, not delivered), Handling (delivered, the deadline runs) or
 * Replying (a REPLY was accepted into a transmit slot; the entry stays until its final
 * ACK).
 * @ingroup link_call */
#ifndef TPP_LINK_CORE_CALLS_IN_H_
#define TPP_LINK_CORE_CALLS_IN_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Admission of a REQUEST (spec.md section 5.4 step 8): call_id already open is
 * MALFORMED, no free entry is BUSY; else the entry is reserved; *entry is its index.
 * Returns OK, *status is the answer to give now. @param l the link @param channel the
 * channel the REQUEST came on @param h the head of the REQUEST @param entry receives the
 * index of the reserved entry @param status receives the status to answer with now
 * @return TPP_LINK_OK, or INVALID_ARGUMENT for NULL */
int32_t tpp_link_callee_admit(tpp_link *l, uint32_t channel, const tpp_link_msg_head *h,
                              uint32_t *entry, uint32_t *status);

/**
 * Completion of a REQUEST: the entry becomes Handling, the deadline starts, on_request
 * runs; *status is the final ACK status (the handler result mapped, the entry freed when
 * it is not OK). A reply accepted inside the handler makes the status OK whatever the
 * result, and a result other than OK is then counted as HANDLER_BAD_RESULT (spec.md
 * section 7.3). NOT_FOUND when the entry is not Reserved. @param l the link @param entry
 * the index of the Reserved entry @param m the completed REQUEST @param status receives
 * the final ACK status @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_link_callee_deliver(tpp_link *l, uint32_t entry, const tpp_link_rx_msg *m,
                                uint32_t *status);

/**
 * Answers a served call (tpp_link_reply): NOT_FOUND when the call is freed, answered or
 * never was; then NOT_OPEN (state not OPEN), TOO_LARGE (above min(peer max_message, own
 * slot size)), NO_CODEC (a payload and no codec), WOULD_BLOCK (counted) when the channel
 * has an acknowledged message in flight or no slot is free; else accepts the REPLY into a
 * transmit slot and moves the entry to Replying. @param l the link @param call_id the id
 * of the served call @param status the status of the call's result @param payload the
 * response, or the error detail @param len the bytes of payload @return TPP_LINK_OK, or
 * an error code as above
 */
int32_t tpp_link_callee_reply(tpp_link *l, uint32_t call_id, int32_t status,
                              const uint8_t *payload, uint32_t len);

/** A CANCEL arrived: a Handling call is freed and EV_CALL_CANCELLED raised; a Reserved,
 * Replying or unknown one has no effect. Always OK. @param l the link @param call_id the
 * id the CANCEL names @return TPP_LINK_OK, or INVALID_ARGUMENT for NULL */
int32_t tpp_link_callee_cancel(tpp_link *l, uint32_t call_id);

/** The final ACK of a REPLY arrived (or its ninth BUSY): frees the Replying entry of
 * d->call_id. @param l the link @param d the end of the REPLY @return TPP_LINK_OK, or
 * NOT_FOUND when no Replying entry has that call_id */
int32_t tpp_link_callee_replied(tpp_link *l, const tpp_link_tx_done *d);

/** Frees a Reserved entry whose REQUEST was answered with an error or whose reassembly
 * slot timed out; NOT_FOUND for any other state. @param l the link @param entry the index
 * of the entry @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_callee_release(tpp_link *l, uint32_t entry);

/** Frees Handling calls whose deadline passed, raising EV_CALL_EXPIRED, and counts
 * calls_expired (a Replying call has no timer). @param l the link @return TPP_LINK_OK
 * when a call expired, else NOT_FOUND */
int32_t tpp_link_callee_expire(tpp_link *l);

/** The earliest served-call deadline, in wrapping milliseconds; NOT_FOUND when none runs.
 * @param l the link @param when receives the deadline @return TPP_LINK_OK, or an error
 * code as above */
int32_t tpp_link_callee_deadline(const tpp_link *l, uint32_t *when);

/** Frees every entry (a session loss); no event of its own is raised for a Handling call,
 * SESSION_LOST tells the application (spec.md section 8.7). @param l the link @return
 * TPP_LINK_OK */
int32_t tpp_link_callee_clear(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CALLS_IN_H_ */
