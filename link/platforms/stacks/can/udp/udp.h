// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/udp/udp.h
 * TEST ONLY: a CAN port (can.h) that carries each CAN frame in one UDP datagram between
 * two sockets on 127.0.0.1, so that two programs, a C link and a Go link, can share a
 * session over CAN frames with no bus and no controller. No real device speaks this. The
 * datagram is a 4-byte big-endian identifier, a flags byte (bit 0 EXT, bit 1 FD, bit 2
 * BRS), a length byte n and n data bytes: exactly 6 + n bytes. A datagram that is not a
 * valid frame is dropped without a word and not counted. There is no arbitration, no ACK
 * and no error state: the port is always error-active, a frame is "sent" when its
 * datagram is written, and a datagram that the system drops is lost for good (the binding
 * repairs it as it does a lost frame). Capabilities: FD and in-order writes. It is the
 * same port as the Go one (link/can UDP) and the bytes are those of its design note. Name
 * for tpp_can_open: "LOCAL,PEER", each "127.0.0.1:PORT" (an optional "udp:" before it).
 * Only this file's own functions are public; the port functions are those of can.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_UDP_UDP_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_UDP_UDP_H_

#include <stdint.h>

#include "link/platforms/stacks/can/can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The datagram bytes of a frame, at most 6 + 64. */
#define TPP_CAN_UDP_MAX 70u

/** The descriptor of the socket of an open port (to poll it); -1 for a closed one.
 * @param c the port @return the descriptor, or -1 */
int tpp_can_udp_fd(const tpp_can *c);

/** The number of SENT events that wait for tpp_can_next (frames written whose event was
 * not taken): a loop that has some can go on at once, with no wait. 0 for a closed port.
 * @param c the port @return the number of SENT events that wait */
uint32_t tpp_can_udp_pending(const tpp_can *c);

/** The local UDP port of an open port (useful when it was opened with port 0); 0 for a
 * closed one. @param c the port @return the local UDP port, or 0 */
uint16_t tpp_can_udp_port(const tpp_can *c);

/** Writes the datagram of a frame into out (TPP_CAN_UDP_MAX bytes): its length, or 0 when
 * the frame is not valid (its length not in its format, an identifier too large, BRS
 * without FD).
 * @param f the frame @param out where the datagram goes, TPP_CAN_UDP_MAX bytes @return
 * the length of the datagram, or 0 */
uint32_t tpp_can_udp_encode(const tpp_can_frame *f, uint8_t *out);

/** Reads a datagram: 1 and the frame when it is exactly one valid frame, 0 for any other
 * (dropped without a word). @param b the datagram @param n its bytes
 * @param f where the frame goes @return 1 or 0 */
int32_t tpp_can_udp_decode(const uint8_t *b, uint32_t n, tpp_can_frame *f);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_UDP_UDP_H_ */
