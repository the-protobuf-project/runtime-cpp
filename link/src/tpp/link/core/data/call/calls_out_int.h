// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_out_int.h
 * Internal to the caller side of calls: what calls_out*.c share (the table search, the
 * completion of a call, stopping one by cancel or deadline, and the private marks of an
 * entry). Nothing outside calls_out*.c includes it.
 * @ingroup link_call */
#ifndef TPP_LINK_CORE_CALLS_OUT_INT_H_
#define TPP_LINK_CORE_CALLS_OUT_INT_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/data/trace_msg.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Private state of an entry while a session loss completes the open calls: it keeps the
 * entry taken, so that a callback cannot issue a call. */
enum {
    TPP_LINK_CO_FAILED = 5 /**< failed by a session loss, its completion not yet run */
};

/** Bits of tpp_link_call_out.spare[1]: the REQUEST ended with final ACK OK (the CANCEL
 * may go); the CANCEL was given to the channel; from bit 2 up (with TPP_LINK_TRACE) the
 * retransmissions of the REQUEST. */
enum {
    TPP_LINK_COF_REQ_DONE = 1,      /**< the REQUEST ended with final ACK OK */
    TPP_LINK_COF_CANCEL_QUEUED = 2, /**< the CANCEL was given to the channel */
    TPP_LINK_COF_RETX_SHIFT = 2 /**< the shift of the REQUEST's retransmission count */
};

/** The index of the entry that holds call_id (any state but free); NOT_FOUND when there
 * is none. @param l the link @param call_id the id to look for @return the index of the
 * entry, or NOT_FOUND */
int32_t tpp_link_co_find(const tpp_link *l, uint32_t call_id);

/** The transmit slot of the REQUEST of Issued, Replied or Cancelling entry index when it
 * is queued or waits for a BUSY resend (so it can be dropped); else 0. @param l the link
 * @param index the index of the entry @return the transmit slot of the REQUEST, or 0 */
uint32_t tpp_link_co_droppable(const tpp_link *l, uint32_t index);

/** Frees entry index (all bytes zero). @param l the link @param index the index of the
 * entry */
void tpp_link_co_free(tpp_link *l, uint32_t index);

/** The completion of a call as it was kept in its entry: taken out of the entry first, so
 * the entry can be freed or reused before the callback runs. */
typedef struct tpp_link_co_cb {
    void *user;                   /**< user pointer of the call */
    tpp_link_result_fn on_result; /**< on_result of the call, or NULL */
    uint32_t call_id;             /**< the call's id */
#if TPP_LINK_TRACE
    uint8_t channel; /**< for the DONE event: the channel of the call */
    uint8_t retx;    /**< for the DONE event: the retransmissions of its REQUEST */
#endif
} tpp_link_co_cb;

/** Takes the callback out of entry index (the entry keeps none). @param l the link
 * @param index the index of the entry @param cb receives the callback */
void tpp_link_co_take(tpp_link *l, uint32_t index, tpp_link_co_cb *cb);

/**
 * Runs the on_result that cb holds with status and payload (tpp_link_ev_result, the one
 * path; the payload is the response or the error detail of a REPLY). Inline: a frame of
 * its own on the deepest paths cost more than the call saved. @param l the link @param cb
 * the callback taken out of the entry @param status the status of the call's result
 * @param payload the response or the error detail, or NULL @param len the bytes of
 * payload
 */
static inline void tpp_link_co_fire(tpp_link *l, const tpp_link_co_cb *cb,
                                    uint32_t status, const uint8_t *payload,
                                    uint32_t len) {
    TPP_LINK_TR_CALLED(l, cb, status);
    (void)tpp_link_ev_result(l, cb->on_result, cb->user, cb->call_id, status, payload,
                             len);
}

/**
 * Ends an Issued or Waiting call by cancel or deadline (spec.md section 14.4), completing
 * it with status (CANCELLED or DEADLINE_EXCEEDED): a REQUEST still queued or waiting for
 * a BUSY resend is dropped and the entry freed; else the entry becomes Cancelling and its
 * CANCEL is queued as soon as the REQUEST has its final ACK OK and the channel is free.
 * The completion runs after the table is consistent. @param l the link @param index the
 * index of the entry @param status the status the call completes with
 */
void tpp_link_co_stop(tpp_link *l, uint32_t index, uint32_t status);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_CALLS_OUT_INT_H_ */
