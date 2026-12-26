/**
 * @file hello.h
 * The session layer, part one (spec.md sections 8.1 to 8.3, 8.7 and 14.1): the HELLO rules, the nonce, the transitions between
 * CLOSED, HELLO, ESTABLISHED and OPEN, and the session-lost procedure. It may call the data modules (to clear them) and events;
 * the data modules never call it and ask for a loss with tpp_link_ev_request_loss. A stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_HELLO_H_
#define TPP_LINK_CORE_HELLO_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Transport up from CLOSED (anything else is ignored with OK): takes nonce as my_nonce, state HELLO, a HELLO pending, repeat timer started. */
int32_t tpp_link_hello_up(tpp_link *l, uint32_t nonce);

/** Transport down: the session-lost procedure with TRANSPORT_DOWN, then CLOSED at once. */
int32_t tpp_link_hello_down(tpp_link *l);

/** Local close (spec.md section 8.5): clears everything with no EV_LOST; from ESTABLISHED or OPEN queues the CLOSE; from HELLO CLOSED at once. */
int32_t tpp_link_hello_close(tpp_link *l, uint32_t reason);

/** A valid HELLO arrived: steps 1 to 5 of spec.md section 8.2 (own nonce, restart test, version check and ESTABLISHED, same nonce, reply rule). */
int32_t tpp_link_hello_packet(tpp_link *l, const tpp_link_pkt *hello);

/** A DATA or ACK packet arrived in state HELLO (the stray rule): a HELLO is pending, at most one per 100 ms. */
int32_t tpp_link_hello_stray(tpp_link *l);

/** The repeat timer of state HELLO: a HELLO is pending again and the interval doubles (500 ms to 4000 ms). */
int32_t tpp_link_hello_timer(tpp_link *l);

/** True (OK) when a HELLO is pending and may be sent now, NOT_FOUND otherwise. */
int32_t tpp_link_hello_pending(const tpp_link *l);

/** Builds the pending HELLO at the moment it is taken (E = 1 in ESTABLISHED or OPEN, the echo of the peer nonce), and notes the time. */
int32_t tpp_link_hello_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len);

/** Builds the queued local CLOSE packet (control, channel 0 with opcode CLOSE, seq, the reason byte) and, once taken, the state is CLOSED. */
int32_t tpp_link_hello_build_close(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len);

/**
 * The session-lost procedure (spec.md section 8.7) with cause (a TPP_LINK_LOST_* value; 0 for a local close, which raises no EV_LOST):
 * fails every message and call, clears sequence state, slots and tables, counts sessions_lost, raises EV_LOST, then state HELLO with a
 * new nonce if the transport is up, else CLOSED.
 */
int32_t tpp_link_session_lose(tpp_link *l, uint32_t cause);

/** The earliest session timer (HELLO repeat in state HELLO, setup timeout), in wrapping milliseconds; NOT_FOUND when none runs. */
int32_t tpp_link_session_deadline(const tpp_link *l, uint32_t *when);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_HELLO_H_ */
