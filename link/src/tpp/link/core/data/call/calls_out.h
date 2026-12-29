// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/data/call/calls_out.h
 * Caller side of a call (spec.md sections 7.4 and 7.5, state machine 14.4): the table of issued calls, REPLY matching, deadlines,
 * cancel. An entry is Issued (REQUEST queued or in flight), Waiting (REQUEST has its final ACK OK), Replied (REPLY arrived first, the
 * REQUEST's own ACK still awaited) or Cancelling (completed by cancel or deadline, the CANCEL not yet acknowledged). Neither Replied nor
 * Cancelling is visible to the application. Internals shared by calls_out*.c are in calls_out_int.h.
 * @ingroup link_call */
#ifndef TPP_LINK_CORE_CALLS_OUT_H_
#define TPP_LINK_CORE_CALLS_OUT_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Issues a call: the local rejections of spec.md section 6.7 in their order (NOT_OPEN, UNKNOWN_ID, TOO_LARGE, NO_CODEC), then WOULD_BLOCK
 * (counted, CAN_SEND flag set) when the table is full or the channel cannot take the REQUEST; else takes an entry, numbers it (u16 counter
 * from 1, skipping 0 and every id still in the table) and queues the REQUEST; *call_id receives the number. The entry is freed again when
 * the queue refuses, and the counter does not move.
 */
int32_t tpp_link_caller_start(tpp_link *l, const tpp_link_call_args *a, uint32_t *call_id);

/**
 * Completes the call with CANCELLED (on_result runs) and marks it Cancelling (spec.md section 14.4); a REQUEST still queued or waiting for a
 * BUSY resend is dropped and the entry freed. NOT_FOUND for no call, a completed call and a call in Replied; OK for one in Cancelling.
 */
int32_t tpp_link_caller_cancel(tpp_link *l, uint32_t call_id);

/** A REPLY arrived (completion of a REPLY message): completes the call, or drops it; *status is the final ACK status, always OK. */
int32_t tpp_link_caller_reply(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status);

/** The final ACK of a REQUEST or a CANCEL of an issued call arrived (or the REQUEST ended): the table transitions of spec.md section 14.4. */
int32_t tpp_link_caller_acked(tpp_link *l, const tpp_link_tx_done *d);

/** The time remaining of issued call index, 1..2097151 ms, for the deadline field of a REQUEST built now (first send or resend after BUSY); NOT_FOUND when the call is no longer Issued. */
int32_t tpp_link_caller_request(const tpp_link *l, uint32_t index, uint32_t *remaining_ms);

/** Completes calls whose deadline passed with DEADLINE_EXCEEDED, counts calls_expired, and drops what the table no longer wants sent (a REQUEST of a call in Replied or Cancelling that waits for a BUSY resend). */
int32_t tpp_link_caller_expire(tpp_link *l);

/** Drops the REQUEST of every call in Replied or Cancelling that waits for a BUSY resend and frees its entry (spec.md section 7.4); the receive path calls it when a BUSY ACK was processed. */
int32_t tpp_link_caller_settle(tpp_link *l);

/** The earliest call deadline, in wrapping milliseconds (now when a dropped REQUEST is to be settled); NOT_FOUND when no timer runs. */
int32_t tpp_link_caller_deadline(const tpp_link *l, uint32_t *when);

/** Queues the CANCEL of every Cancelling call whose REQUEST is acknowledged and whose channel is free; the message layer calls it when any own message ended. */
int32_t tpp_link_caller_flush(tpp_link *l);

/** A session loss, first part: a call in Replied or Cancelling is freed silently, an open one stays taken (failed, no timer) for tpp_link_caller_fail to report; restarts the call counter at 1. Runs no callback. */
int32_t tpp_link_caller_clear(tpp_link *l);

/** A session loss, second part: completes every call that tpp_link_caller_clear kept with UNAVAILABLE and frees its entry. */
int32_t tpp_link_caller_fail(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CALLS_OUT_H_ */
