// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/trace_msg.h
 * The trace sites that read the state of the channels and of the call tables
 * (docs/tracing-events.md, section 4): each macro is ((void)0) with TPP_LINK_TRACE 0 and
 * a call of a function of trace_msg.c with it on. The functions only read; they build the
 * event from what the module has at hand and give it to tpp_link_trace_emit (trace.h).
 * @ingroup link_data */
#ifndef TPP_LINK_CORE_TRACE_MSG_H_
#define TPP_LINK_CORE_TRACE_MSG_H_

#include <stdint.h>

#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/events/trace.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The record of a finished call that calls_out_int.h defines. */
struct tpp_link_co_cb;

#if TPP_LINK_TRACE
/** START of a PUBLISH, ITEM or RITEM that chtx_queue accepted (the REQUEST has its own in
 * caller_start, the REPLY has none). @param l the link @param r the message accepted */
void tpp_link_trace_queued(tpp_link *l, const tpp_link_tx_req *r);
/** START of an END, GRANT or RGRANT that a call entry put in flight (a CANCEL has none).
 * @param l the link @param channel the channel @param kind the kind of the message
 * @param call_index the index of the call entry */
void tpp_link_trace_entry(tpp_link *l, uint32_t channel, uint32_t kind,
                          uint32_t call_index);
/** FIRST_OUT, or RETX when the packet is taken again, for the packet of m (n payload
 * bytes) that channel ch takes now; call it before the bookkeeping of the taken packet.
 * @param l the link @param ch the channel @param c its state @param m the message
 * @param n the payload bytes of the packet */
void tpp_link_trace_taken(tpp_link *l, uint32_t ch, const tpp_link_channel *c,
                          const tpp_link_chtx_msg *m, uint32_t n);
/** FIRST_OUT of a best-effort message (n payload bytes in this packet of slot s) and,
 * with its last packet, DONE. @param l the link @param ch the channel @param s the
 * transmit slot @param m the message @param n the payload bytes of the packet */
void tpp_link_trace_be(tpp_link *l, uint32_t ch, const tpp_link_tx_slot *s,
                       const tpp_link_chtx_msg *m, uint32_t n);
/** ACKED for the final ACK or BUSY that matches the message that channel c has in flight.
 * @param l the link @param c the channel @param ack the ACK packet */
void tpp_link_trace_acked(tpp_link *l, const tpp_link_channel *c,
                          const tpp_link_pkt *ack);
/** IN for a whole message m that arrived and was admitted, before it is delivered.
 * @param l the link @param m the message */
void tpp_link_trace_in(tpp_link *l, const tpp_link_rx_msg *m);
/** DONE of an acknowledged publish or of an item, END or grant that ended with its final
 * ACK d. @param l the link @param d the end of the message */
void tpp_link_trace_done(tpp_link *l, const tpp_link_tx_done *d);
/** DONE of a publish that failed with the session (kind PUBLISH, status UNAVAILABLE).
 * @param l the link @param s the transmit slot of the publish */
void tpp_link_trace_lost(tpp_link *l, const tpp_link_tx_slot *s);
/** DONE of the call call_id that this end serves (status of spec.md section 7.5).
 * @param l the link @param channel the channel of the call @param call_id the id of the
 * call
 * @param status the status of the call */
void tpp_link_trace_served(tpp_link *l, uint32_t channel, uint32_t call_id,
                           uint32_t status);
/** DONE of each call that this end serves when its table is cleared by a session loss.
 * @param l the link @param e the entry of the served call */
void tpp_link_trace_loss(tpp_link *l, const tpp_link_call_in *e);
/** DONE of an issued call whose completion cb is about to run with status. @param l the
 * link @param cb the completion of the call @param status the status it runs with */
void tpp_link_trace_called(tpp_link *l, const struct tpp_link_co_cb *cb, uint32_t status);
/** HANDLER_BEGIN or HANDLER_END (result: what the handler returned) around the handler of
 * a message of kind. @param l the link @param code HANDLER_BEGIN or HANDLER_END
 * @param channel the channel @param kind the kind of the message @param id the method or
 * topic id @param call_id the id of the call @param result what the handler returned */
void tpp_link_trace_handler(tpp_link *l, uint32_t code, uint32_t channel, uint32_t kind,
                            uint32_t id, uint32_t call_id, int32_t result);
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_QUEUED(l, r) tpp_link_trace_queued((l), (r))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_ENTRY(l, channel, kind, index) \
    tpp_link_trace_entry((l), (channel), (kind), (index))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_TAKEN(l, ch, c, m, n) tpp_link_trace_taken((l), (ch), (c), (m), (n))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_BE(l, ch, s, m, n) tpp_link_trace_be((l), (ch), (s), (m), (n))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_ACKED(l, c, ack) tpp_link_trace_acked((l), (c), (ack))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_IN(l, m) tpp_link_trace_in((l), (m))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_DONE(l, d) tpp_link_trace_done((l), (d))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_LOST(l, s) tpp_link_trace_lost((l), (s))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_SERVED(l, channel, call_id, status) \
    tpp_link_trace_served((l), (channel), (call_id), (status))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_CALLED(l, cb, status) tpp_link_trace_called((l), (cb), (status))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_LOSS(l, e) tpp_link_trace_loss((l), (e))
/** On: the call of the function of trace_msg.c. */
#define TPP_LINK_TR_HDL(l, code, channel, kind, id, call_id, result) \
    tpp_link_trace_handler((l), (code), (channel), (kind), (id), (call_id), (result))
#else
/** Off: not code. */
#define TPP_LINK_TR_QUEUED(l, r) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_ENTRY(l, channel, kind, index) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_TAKEN(l, ch, c, m, n) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_BE(l, ch, s, m, n) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_ACKED(l, c, ack) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_IN(l, m) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_DONE(l, d) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_LOST(l, s) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_SERVED(l, channel, call_id, status) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_CALLED(l, cb, status) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_LOSS(l, e) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_HDL(l, code, channel, kind, id, call_id, result) ((void)0)
#endif

#ifdef __cplusplus
}
#endif
#endif /* TPP_LINK_CORE_TRACE_MSG_H_ */
