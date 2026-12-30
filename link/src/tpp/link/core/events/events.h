// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/events/events.h
 * Events and counters. This is the only module that calls an application callback
 * (on_message, on_request, on_event and every on_result): it sets the in-callback flag
 * around each call, so that receive, tick and the like answer BAD_STATE from inside one.
 * It also holds the pending-loss mark by which a module below the session asks for a
 * session loss. Every function returns TPP_LINK_OK (or a documented negative code); none
 * looks at the state of the session.
 * @ingroup link_events */
#ifndef TPP_LINK_CORE_EVENTS_H_
#define TPP_LINK_CORE_EVENTS_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Counter ids: the index into the counters array, in the order of tpp_link_counters
 * (spec.md sections 3.6 and 13). */
enum {
    /** @{ */ TPP_LINK_C_PACKETS_IN = 0,
    TPP_LINK_C_PACKETS_OUT,
    TPP_LINK_C_RETRANSMITS,
    TPP_LINK_C_SESSIONS_OPENED,
    /**< packets taken and sent, retransmissions, sessions opened */ /** @} */
    /** @{ */ TPP_LINK_C_SESSIONS_LOST,
    TPP_LINK_C_WOULD_BLOCK,
    TPP_LINK_C_CALLS_EXPIRED,
    TPP_LINK_C_HANDLER_BAD_RESULT,
    /**< sessions lost, sends answered WOULD_BLOCK, calls ended by their deadline, handler
     * results that were not a status */ /** @} */
    /** @{ */ /** One counter per drop reason of spec.md section 3.6, in that order: */
    TPP_LINK_C_BAD_FORMAT,
    TPP_LINK_C_BAD_TYPE,
    TPP_LINK_C_RESERVED_FLAG,
    TPP_LINK_C_TRUNCATED,
    TPP_LINK_C_BAD_VARINT,
    TPP_LINK_C_BAD_FRAGMENT,
    TPP_LINK_C_BAD_HELLO,
    TPP_LINK_C_CRC,
    TPP_LINK_C_COBS,
    TPP_LINK_C_FRAME_TOO_LONG,
    TPP_LINK_C_EMPTY_FRAME,
    TPP_LINK_C_OVERSIZE,
    TPP_LINK_C_NOT_ESTABLISHED,
    TPP_LINK_C_STALE_SEQ,
    TPP_LINK_C_GAP,
    TPP_LINK_C_NO_SLOT,
    TPP_LINK_C_NO_CHANNEL,
    TPP_LINK_C_UNSOLICITED_ACK,
    TPP_LINK_C_BAD_ACK,
    TPP_LINK_C_PROTOCOL, /** @} */
    /** @{ */ /** A refused message, counted whether or not an ACK was sent, under the
                 name of the status it is answered with: */
    TPP_LINK_C_REFUSED_NOT_OPEN,
    TPP_LINK_C_REFUSED_UNKNOWN_ID,
    TPP_LINK_C_REFUSED_UNSUPPORTED,
    TPP_LINK_C_REFUSED_NO_HANDLER,
    TPP_LINK_C_REFUSED_MALFORMED,
    TPP_LINK_C_REFUSED_TOO_LARGE,
    TPP_LINK_C_REFUSED_BUSY, /** @} */
    /** @{ */ TPP_LINK_C_PLAIN,
    TPP_LINK_C_NO_KEYS,
    TPP_LINK_C_REPLAY,
    TPP_LINK_C_AUTH /**< only a build with security counts these four (spec.md section 3.6) */ /** @} */
};
TPP_LINK_STATIC_ASSERT((int)TPP_LINK_C_REFUSED_BUSY == (int)TPP_LINK_COUNTER_N - 1 &&
                           (int)TPP_LINK_C_AUTH == (int)TPP_LINK_COUNTER_N + 3,
                       "35 counters, 4 more with security");

#if TPP_LINK_TRACE
/** Counts one occurrence of counter id (a TPP_LINK_C_* value; nothing when built with
 * TPP_LINK_COUNTERS=0) and, for a counter that counts a dropped unit, tells the trace
 * hook (PKT_DROP). Out of line with call tracing: see trace.c. @param l the link
 * @param id the counter id */
void tpp_link_cnt_inc(tpp_link *l, uint32_t id);
#else
/** Counts one occurrence of counter id (a TPP_LINK_C_* value); nothing when built with
 * TPP_LINK_COUNTERS=0. @param l the link @param id the counter id */
static inline void tpp_link_cnt_inc(tpp_link *l, uint32_t id) {
#if TPP_LINK_COUNTERS
    if (id < (uint32_t)TPP_LINK_COUNTER_N + (TPP_LINK_SECURITY ? 4u : 0u)) {
        l->counters[id] += 1u;
    }
#else
    (void)l;
    (void)id;
#endif
}
#endif /* TPP_LINK_TRACE */

/** Counts the refused status of a final ACK status 1..7 (BUSY, TOO_LARGE, UNKNOWN_ID,
 * UNSUPPORTED, NOT_OPEN, NO_HANDLER, MALFORMED). @param l the link @param ack_status the
 * final ACK status @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT for a status
 * outside 1..7 (8 too with security) */
int32_t tpp_link_cnt_refused(tpp_link *l, uint32_t ack_status);

/** Calls on_event(code, arg) if the application set one. Runs inside the in-callback
 * guard. @param l the link @param code the TPP_LINK_EV_* code @param arg its argument
 * @return TPP_LINK_OK */
int32_t tpp_link_ev_raise(tpp_link *l, uint32_t code, int32_t arg);

#if TPP_LINK_STREAMING

/** Like tpp_link_ev_raise with a second argument (tpp_link_event.arg2), for the events
 * that need two values (STREAM_FAILED). @param l the link @param code the TPP_LINK_EV_*
 * code @param arg its argument @param arg2 its second argument @return TPP_LINK_OK */
int32_t tpp_link_ev_raise2(tpp_link *l, uint32_t code, int32_t arg, int32_t arg2);

/**
 * Runs the item handler of a direction (on_item when callee is 1, an ITEM at the callee;
 * else on_ritem, an RITEM at the caller) inside the callback guard; *result is its
 * result, NO_HANDLER when there is none.
 * @param l the link @param callee 1 at the callee, 0 at the caller @param it the item
 * @param result receives the handler's result @return TPP_LINK_OK, or
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer
 */
int32_t tpp_link_ev_item(tpp_link *l, uint32_t callee, const tpp_link_item *it,
                         int32_t *result);

#endif

/** Calls on_message for a delivered publish; *result is the handler's result
 * (TPP_LINK_OK, E_BUSY, E_NO_HANDLER if none set, ...). @param l the link @param m the
 * publish @param result receives the handler's result @return TPP_LINK_OK, or
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer */
int32_t tpp_link_ev_message(tpp_link *l, const tpp_link_message *m, int32_t *result);

/**
 * The final ACK status for the result of a handler (on_message or on_request), spec.md
 * section 7.3: OK, BUSY, NO_HANDLER, UNKNOWN_ID and UNSUPPORTED map to their status,
 * INVALID_ARGUMENT is the handler's MALFORMED. Any other result is answered MALFORMED and
 * counted in HANDLER_BAD_RESULT (the refused counter is the caller's, as for every
 * refusal). Writes *status; returns OK.
 * @param l the link @param result the handler's result @param status receives the final
 * ACK status @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer
 */
int32_t tpp_link_ev_answer(tpp_link *l, int32_t result, uint32_t *status);

/** Calls on_request for a delivered REQUEST; *result is the handler's result; NO_HANDLER
 * if none is set. @param l the link @param r the request @param result receives the
 * handler's result @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer
 */
int32_t tpp_link_ev_request(tpp_link *l, const tpp_link_request *r, int32_t *result);

/** Calls an on_result (NULL is skipped) with a result built from the arguments; the
 * payload (the response, or the error detail of a REPLY) whenever it is not NULL.
 * @param l the link @param on_result the callback, or NULL @param user its user pointer
 * @param call_id the call id (0 for a publish) @param status the status @param payload
 * the payload, or NULL @param payload_len the bytes at payload @return TPP_LINK_OK */
int32_t tpp_link_ev_result(tpp_link *l, tpp_link_result_fn on_result, void *user,
                           uint32_t call_id, uint32_t status, const uint8_t *payload,
                           uint32_t payload_len);

/** Asks the application's nonce source (config nonce) for a fresh nonce, inside the
 * in-callback guard; NOT_FOUND (and *nonce 0) when none is set. @param l the link
 * @param nonce receives the nonce @return TPP_LINK_OK, TPP_LINK_E_NOT_FOUND, or
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer */
int32_t tpp_link_ev_nonce(tpp_link *l, uint32_t *nonce);

/** Marks that the session must be lost with cause (a TPP_LINK_LOST_* value, or 0 for
 * none). The entry point acts on it. @param l the link @param cause the TPP_LINK_LOST_*
 * cause, or 0 @return TPP_LINK_OK */
int32_t tpp_link_ev_request_loss(tpp_link *l, uint32_t cause);

/** Reads and clears the pending-loss mark; *cause is the cause, NOT_FOUND when none is
 * pending. @param l the link @param cause receives the cause @return TPP_LINK_OK,
 * TPP_LINK_E_NOT_FOUND, or TPP_LINK_E_INVALID_ARGUMENT for a NULL pointer */
int32_t tpp_link_ev_take_loss(tpp_link *l, uint32_t *cause);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_EVENTS_H_ */
