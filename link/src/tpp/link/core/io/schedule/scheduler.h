// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/schedule/scheduler.h
 * The send scheduler (spec.md section 5.5) and the wire framing of what it picks: CLOSE,
 * HELLO, pending ACKs, then DATA of the lowest channel; the CRC trailer and the COBS
 * stream frame (with the extra 00 in front where section 4.4 asks for it). All in
 * scheduler.c. Nothing is staged on the stack: a packet is built in the unit buffer
 * itself, at the place tpp_link_sched_stage names, and framed in place.
 * @ingroup link_schedule */
#ifndef TPP_LINK_CORE_SCHEDULER_H_
#define TPP_LINK_CORE_SCHEDULER_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * tpp_link_poll_send after the argument checks: picks at most one packet by the order of
 * spec.md section 5.5 and the table of what each state may return, builds it, frames it,
 * counts packets_out. *out_len is 0 when there is nothing to send.
 * @param l the link @param out the caller's buffer @param cap the bytes at out
 * @param out_len receives the unit size, 0 when nothing is sent @return TPP_LINK_OK,
 * TPP_LINK_E_BUFFER_TOO_SMALL, or the error of the build or the framing
 */
int32_t tpp_link_sched_next(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len);

/**
 * Where a packet must be built so that tpp_link_sched_frame can frame it without a second
 * buffer: *room is how many packet bytes fit there (the CRC trailer, when there is one,
 * is already deducted). On a datagram binding it is out itself; on a stream binding it is
 * the tail of out, so that the COBS encoder runs forward over it without overtaking it.
 * NULL (and *room 0) when cap is too small for any packet.
 * @param l the link @param out the caller's buffer @param cap the bytes at out
 * @param room receives the packet bytes that fit @return where to build the packet, or
 * NULL
 */
uint8_t *tpp_link_sched_stage(const tpp_link *l, uint8_t *out, uint32_t cap,
                              uint32_t *room);

/**
 * Frames one packet for the wire into out: the packet alone on a datagram binding with
 * integrity and order, plus the CRC trailer (prefix: my nonce then the peer nonce, or 8
 * zero bytes for a HELLO) where the facts need it, plus the COBS frame and the 00
 * delimiter on a stream binding. *out_len is the unit size. BUFFER_TOO_SMALL if cap is
 * short. packet is either exactly the pointer that tpp_link_sched_stage returned (framed
 * in place) or a buffer that does not overlap out (copied there first). A taken frame is
 * noted for the 100 ms rule of the extra 00.
 * @param l the link @param packet the packet @param len the bytes at packet @param out
 * the caller's buffer @param cap the bytes at out @param out_len receives the unit size
 * @return TPP_LINK_OK, TPP_LINK_E_BUFFER_TOO_SMALL, TPP_LINK_E_INVALID_ARGUMENT, or the
 * result of tpp_link_sched_stream
 */
int32_t tpp_link_sched_frame(tpp_link *l, const uint8_t *packet, uint32_t len,
                             uint8_t *out, uint32_t cap, uint32_t *out_len);

/**
 * The stream part of tpp_link_sched_frame (sched_stream.c): the len bytes at stage (the
 * packet and its CRC trailer, when it has one) become [00] COBS(them) 00 in out, the
 * extra 00 only on the first frame after up and 100 ms or more after the last frame
 * taken; *out_len is the unit size. The encoder runs forward from the tail of the unit
 * buffer, so stage and out are the same buffer (tpp_link_sched_stage). A stream link
 * only: with the build option TPP_LINK_STREAM 0 there is none, and this returns
 * TPP_LINK_E_UNSUPPORTED.
 * @param l the link @param stage the packet and its trailer @param len the bytes at stage
 * @param out the unit buffer @param out_len receives the unit size @return TPP_LINK_OK,
 * or TPP_LINK_E_UNSUPPORTED
 */
int32_t tpp_link_sched_stream(tpp_link *l, uint8_t *stage, uint32_t len, uint8_t *out,
                              uint32_t *out_len);

/** The packet size S of a new message: min(local usable size, peer max_packet), read when
 * its first packet is made (spec.md section 4.2). @param l the link @param size receives
 * the packet size @return the result of tpp_link_chtx_packet_size */
int32_t tpp_link_sched_packet_size(const tpp_link *l, uint32_t *size);

/**
 * tpp_link_set_mtu after the entry guard and the argument checks: the unit size now; a
 * message started later uses it, one already started keeps its size. A size below the
 * packet size kept for a message in flight (spec.md section 4.2) requests a loss with the
 * cause MTU, which the caller settles (tpp_link_rx_settle) before it returns.
 * @param l the link @param mtu the unit size @return TPP_LINK_OK
 */
int32_t tpp_link_sched_set_mtu(tpp_link *l, uint32_t mtu);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_SCHEDULER_H_ */
