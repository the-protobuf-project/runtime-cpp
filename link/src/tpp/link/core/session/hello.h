// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/hello.h
 * The session layer, part one (spec.md sections 8.1 to 8.3, 8.7 and 14.1): the HELLO
 * rules, the nonce, the transitions between CLOSED, HELLO, ESTABLISHED and OPEN, and the
 * session-lost procedure. It may call the data modules (to clear them) and events; the
 * data modules never call it and ask for a loss with tpp_link_ev_request_loss.
 * Implemented in hello.c (transport and close, session loss), hello_rx.c (HELLO rules of
 * section 8.2, timers) and hello_tx.c (the HELLO and CLOSE packets). HELLO schedule:
 * hello_timer is the next timer-driven send and is due while that HELLO waits to be
 * taken; taking a HELLO while the timer is due starts the next interval (500 ms doubled
 * to 4000 ms), taking one for any other reason leaves it. hello_last_taken (with
 * TPP_LINK_SF2_HELLO_TAKEN) is the last stray-caused HELLO in state HELLO and the last
 * HELLO in ESTABLISHED or OPEN.
 * @ingroup link_session */
#ifndef TPP_LINK_CORE_HELLO_H_
#define TPP_LINK_CORE_HELLO_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet/packet.h"

/** Bits of tpp_link_session.hello_bits (the second one is set in ESTABLISHED, after the
 * HELLO bits are cleared on entering it). */
enum { /* NOLINT(performance-enum-size): C11 gives an enum no type */
    TPP_LINK_HB_STRAY = 0x01, /**< the pending HELLO was asked for by the stray rule */
    TPP_LINK_HB_PEER_REFUSED =
        0x02 /**< this side refused the peer's SETUP (setup_refused of spec.md
                section 8.1, this direction): a later SETUP is not processed */
};

#ifdef __cplusplus
extern "C" {
#endif

/** Enters state HELLO (spec.md section 8.2): peer nonce unknown, a HELLO now, the repeat
 * schedule restarts at 500 ms. Does not draw a nonce. @param l the link */
void tpp_link_hello_enter(tpp_link *l);

/** Replaces my_nonce by a fresh one from the nonce source (never 0, never my previous one
 * or the peer's; a counter when the source is missing or gives a bad value). @param l the
 * link */
void tpp_link_hello_renonce(tpp_link *l);

/** The session timer that is due, if any: the HELLO repeat (a HELLO becomes pending) or
 * the setup timeout (the session is lost, SETUP_TIMEOUT). OK if one ran, else NOT_FOUND.
 * @param l the link @return TPP_LINK_OK, or TPP_LINK_E_NOT_FOUND */
int32_t tpp_link_session_expire(tpp_link *l);

/** Transport up from CLOSED (anything else is ignored with OK): takes nonce as my_nonce,
 * state HELLO, a HELLO pending, repeat timer started. @param l the link @param nonce the
 * first my_nonce @return TPP_LINK_OK */
int32_t tpp_link_hello_up(tpp_link *l, uint32_t nonce);

/** Transport down: the session-lost procedure with TRANSPORT_DOWN, then CLOSED at once.
 * @param l the link @return TPP_LINK_OK */
int32_t tpp_link_hello_down(tpp_link *l);

/** Local close (spec.md section 8.5): clears everything with no EV_LOST; from ESTABLISHED
 * or OPEN queues the CLOSE; from HELLO CLOSED at once. @param l the link @param reason
 * the reason byte of the CLOSE @return TPP_LINK_OK */
int32_t tpp_link_hello_close(tpp_link *l, uint32_t reason);

/** A valid HELLO arrived: steps 1 to 5 of spec.md section 8.2 (own nonce, restart test,
 * version check and ESTABLISHED, same nonce, reply rule). @param l the link @param hello
 * the parsed HELLO @return TPP_LINK_OK */
int32_t tpp_link_hello_packet(tpp_link *l, const tpp_link_pkt *hello);

/** A DATA or ACK packet arrived in state HELLO (the stray rule): a HELLO is pending, at
 * most one per 100 ms. @param l the link @return TPP_LINK_OK, or TPP_LINK_E_BAD_STATE
 * outside state HELLO */
int32_t tpp_link_hello_stray(tpp_link *l);

/** The repeat timer of state HELLO, if due and no HELLO waits: a HELLO is pending again
 * (the interval doubles when it is taken). @param l the link @return TPP_LINK_OK when a
 * HELLO became pending, else TPP_LINK_E_NOT_FOUND */
int32_t tpp_link_hello_timer(tpp_link *l);

/** True (OK) when a HELLO is pending and may be sent now, NOT_FOUND otherwise. @param l
 * the link @return TPP_LINK_OK, or TPP_LINK_E_NOT_FOUND */
int32_t tpp_link_hello_pending(const tpp_link *l);

/** Builds the pending HELLO at the moment it is taken (E = 1 in ESTABLISHED or OPEN, the
 * echo of the peer nonce), and notes the time. @param l the link @param out the output
 * buffer @param cap the bytes at out @param len receives the packet length @return the
 * result of tpp_link_pkt_put_hello */
int32_t tpp_link_hello_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len);

/** Builds the queued local CLOSE packet (control, channel 0 with opcode CLOSE, seq, the
 * reason byte) and, once taken, the state is CLOSED. @param l the link @param out the
 * output buffer @param cap the bytes at out @param len receives the packet length @return
 * the result of tpp_link_pkt_put_data, or TPP_LINK_E_NOT_FOUND when no CLOSE is queued */
int32_t tpp_link_hello_build_close(tpp_link *l, uint8_t *out, uint32_t cap,
                                   uint32_t *len);

/**
 * The session-lost procedure (spec.md section 8.7) with cause (a TPP_LINK_LOST_* value; 0
 * for a local close, which raises no EV_LOST): fails every message and call, clears
 * sequence state, slots and tables, counts sessions_lost, raises EV_LOST, then state
 * HELLO with a new nonce if the transport is up, else CLOSED.
 * @param l the link @param cause the TPP_LINK_LOST_* cause, or 0 @return TPP_LINK_OK
 */
int32_t tpp_link_session_lose(tpp_link *l, uint32_t cause);

/** The earliest session timer (HELLO repeat in state HELLO, setup timeout), in wrapping
 * milliseconds; NOT_FOUND when none runs. @param l the link @param when receives the time
 * @return TPP_LINK_OK, or TPP_LINK_E_NOT_FOUND */
int32_t tpp_link_session_deadline(const tpp_link *l, uint32_t *when);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_HELLO_H_ */
