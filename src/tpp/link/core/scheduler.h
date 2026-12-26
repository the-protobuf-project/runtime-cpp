/**
 * @file scheduler.h
 * The send scheduler (spec.md section 5.5) and the wire framing of what it picks: CLOSE, HELLO, pending ACKs, then DATA of the
 * lowest channel; the CRC trailer and the COBS stream frame (with the extra 00 in front where section 4.4 asks for it).
 * A stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_SCHEDULER_H_
#define TPP_LINK_CORE_SCHEDULER_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * tpp_link_poll_send after the argument checks: picks at most one packet by the order of spec.md section 5.5 and the table of what each
 * state may return, builds it, frames it, counts packets_out. *out_len is 0 when there is nothing to send.
 */
int32_t tpp_link_sched_next(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len);

/**
 * Frames one packet for the wire into out: the packet alone on a datagram binding with integrity and order, plus the CRC trailer
 * (prefix: my nonce then the peer nonce, or 8 zero bytes for a HELLO) where the facts need it, plus the COBS frame and the 00
 * delimiter on a stream binding. *out_len is the unit size. BUFFER_TOO_SMALL if cap is short.
 */
int32_t tpp_link_sched_frame(tpp_link *l, const uint8_t *packet, uint32_t len, uint8_t *out, uint32_t cap, uint32_t *out_len);

/** The packet size S of a new message: min(local usable size, peer max_packet), read when its first packet is made (spec.md section 4.2). */
int32_t tpp_link_sched_packet_size(const tpp_link *l, uint32_t *size);

/** tpp_link_set_mtu after the argument checks: the unit size now; a message started later uses it, one already started keeps its size. */
int32_t tpp_link_sched_set_mtu(tpp_link *l, uint32_t mtu);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_SCHEDULER_H_ */
