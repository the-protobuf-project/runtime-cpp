// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/trace_pkt.h
 * The packet sites of call tracing (docs/tracing-events.md): PKT_OUT for a unit handed to
 * the transport and PKT_IN for a unit received and parsed. ((void)0) with TPP_LINK_TRACE
 * 0. PKT_DROP is raised by the drop counters (trace.c, tpp_link_cnt_inc).
 * @ingroup link_io */
#ifndef TPP_LINK_CORE_TRACE_PKT_H_
#define TPP_LINK_CORE_TRACE_PKT_H_

#include <stdint.h>

#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/events/trace.h"

#ifdef __cplusplus
extern "C" {
#endif

#if TPP_LINK_TRACE
/** PKT_IN for the parsed packet p of a unit of size bytes whose control byte is control
 * (p is NULL for a SEALED packet, which has only its type and size). @param l the link
 * @param p the parsed packet, or NULL @param control the control byte @param size the
 * unit size */
void tpp_link_trace_pkt_in(tpp_link *l, const tpp_link_pkt *p, uint32_t control,
                           uint32_t size);
/** PKT_OUT for the unit out of len bytes that the scheduler built (the CRC trailer, if
 * the binding has one, is part of len). @param l the link @param out the unit @param len
 * the bytes at out */
void tpp_link_trace_pkt_out(tpp_link *l, const uint8_t *out, uint32_t len);
/** PKT_IN of a parsed packet. */
#define TPP_LINK_TR_PKT_IN(l, p, control, size) \
    tpp_link_trace_pkt_in((l), (p), (control), (size))
/** PKT_OUT of a built unit. */
#define TPP_LINK_TR_PKT_OUT(l, out, len) tpp_link_trace_pkt_out((l), (out), (len))
#else
/** Off: not code. */
#define TPP_LINK_TR_PKT_IN(l, p, control, size) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_PKT_OUT(l, out, len) ((void)0)
#endif

#ifdef __cplusplus
}
#endif
#endif /* TPP_LINK_CORE_TRACE_PKT_H_ */
