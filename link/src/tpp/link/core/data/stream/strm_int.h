// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_int.h
 * Internal to the streaming modules (strm_*.c): the windows, the table lookups of the
 * open calls and the credit arithmetic of spec.md section 7.7. Nothing else includes it.
 * @ingroup link_stream */
#ifndef TPP_LINK_CORE_STRM_INT_H_
#define TPP_LINK_CORE_STRM_INT_H_

#include "tpp/link/core/layout.h"
#include "tpp/link/core/data/stream/strm.h"

#ifdef __cplusplus
extern "C" {
#endif

#if TPP_LINK_STREAMING

/** The window W of this side. @param l the link @return the window */
static inline uint32_t tpp_link_strm_w(const tpp_link *l) {
    return l->kept.stream_window;
}

/** The window W of the peer, frozen at ESTABLISHED. @param l the link @return the window
 * of the peer */
static inline uint32_t tpp_link_strm_pw(const tpp_link *l) {
    return (uint32_t)l->session.peer_capabilities >> 4;
}

/** The current limit of the receiving end of a stream: (consumed + W) mod 256. @param l
 * the link @param s the counters of the stream @return the limit */
static inline uint8_t tpp_link_strm_cur(const tpp_link *l, const tpp_link_stream *s) {
    return (uint8_t)(s->consumed + tpp_link_strm_w(l));
}

/** True for the three kinds that the caller sends (ITEM, END, RGRANT): they belong to an
 * issued call at the sender and a served call at the receiver. @param kind the kind of
 * the message @return 1 for ITEM, END and RGRANT, else 0 */
static inline int tpp_link_strm_by_caller(uint32_t kind) {
    return kind == (uint32_t)TPP_LINK_KIND_ITEM || kind == (uint32_t)TPP_LINK_KIND_END ||
           kind == (uint32_t)TPP_LINK_KIND_RGRANT;
}

/** The index of the open issued call call_id (Issued or Waiting); NOT_FOUND when there is
 * none. @param l the link @param call_id the id of the call @return the index of the
 * entry, or NOT_FOUND */
int32_t tpp_link_strm_find_o(const tpp_link *l, uint32_t call_id);

/** The index of the served call call_id that is Handling; NOT_FOUND when there is none.
 * @param l the link @param call_id the id of the call @return the index of the entry, or
 * NOT_FOUND */
int32_t tpp_link_strm_find_i(const tpp_link *l, uint32_t call_id);

/** True when entry index of the table of a message of this kind (the sender's table) is
 * open and holds call_id. @param l the link @param kind the kind of the message
 * @param index the index of the entry @param call_id the id of the call @return 1 when it
 * is open and holds call_id, else 0 */
int tpp_link_strm_alive(const tpp_link *l, uint32_t kind, uint32_t index,
                        uint32_t call_id);

/** Raises the credit limit v received for the stream s sent on channel, by spec.md
 * section 7.7 rule 5: a value out of range is ignored, a raise reports CAN_SEND. @param l
 * the link @param s the counters of the stream @param v the limit received @param channel
 * the channel of the call */
void tpp_link_strm_grant(tpp_link *l, tpp_link_stream *s, uint32_t v, uint32_t channel);

#endif

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_STRM_INT_H_ */
