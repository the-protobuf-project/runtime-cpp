/**
 * @file calls_out.h
 * Caller side of a call (spec.md sections 7.4 and 7.5, state machine 14.4): the table of issued calls, REPLY matching, deadlines,
 * cancel. A stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_CALLS_OUT_H_
#define TPP_LINK_CORE_CALLS_OUT_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/chan_rx.h"
#include "tpp/link/core/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Issues a call: takes an entry (WOULD_BLOCK when the table is full), numbers it (u16 counter from 1, skipping 0 and open ids),
 * queues the REQUEST; *call_id receives the number. The entry is freed again when the queue refuses.
 */
int32_t tpp_link_caller_start(tpp_link *l, const tpp_link_call_args *a, uint32_t *call_id);

/** Completes the call with CANCELLED and marks it Cancelling (spec.md section 14.4); NOT_FOUND as in api.md for tpp_link_cancel. */
int32_t tpp_link_caller_cancel(tpp_link *l, uint32_t call_id);

/** A REPLY arrived (completion of a REPLY message): completes the call, or drops it and answers OK; *status is the final ACK status. */
int32_t tpp_link_caller_reply(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status);

/** The final ACK of a REQUEST or a CANCEL of an issued call arrived (or the REQUEST ended): the table transitions of spec.md section 14.4. */
int32_t tpp_link_caller_acked(tpp_link *l, const tpp_link_tx_done *d);

/** The time remaining of issued call index, 1..2097151 ms, for the deadline field of a REQUEST built now (first send or resend after BUSY). */
int32_t tpp_link_caller_request(const tpp_link *l, uint32_t index, uint32_t *remaining_ms);

/** Completes calls whose deadline passed with DEADLINE_EXCEEDED and counts calls_expired. */
int32_t tpp_link_caller_expire(tpp_link *l);

/** The earliest call deadline, in wrapping milliseconds; NOT_FOUND when no call is open. */
int32_t tpp_link_caller_deadline(const tpp_link *l, uint32_t *when);

/** Completes every open call with UNAVAILABLE and frees the table (a session loss). */
int32_t tpp_link_caller_clear(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CALLS_OUT_H_ */
