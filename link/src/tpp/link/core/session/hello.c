// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/hello.c
 * The session layer, part one: transport up and down, local close, entering HELLO and the
 * session-lost procedure (spec.md sections 8.1, 8.5, 8.7 and 14.1). The HELLO rules are
 * in hello_rx.c, the HELLO and CLOSE packets in hello_tx.c.
 * @ingroup link_session */
#include "tpp/link/core/session/hello.h"

#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/core/events/trace.h"
#include "tpp/link/security/sec.h"

/** True when a session exists: ESTABLISHED or OPEN. @param l the link @return 1 in
 * ESTABLISHED or OPEN, else 0 */
static int has_session(const tpp_link *l) {
    return l->session.state == TPP_LINK_STATE_ESTABLISHED ||
           l->session.state == TPP_LINK_STATE_OPEN;
}

/** Clears flag bits of flags2. @param l the link @param bits the TPP_LINK_SF2_* bits to
 * clear */
static void clear2(tpp_link *l, uint32_t bits) {
    l->session.flags2 = (uint8_t)(l->session.flags2 & ~bits);
}

void tpp_link_hello_renonce(tpp_link *l) {
    tpp_link_session *s = &l->session;
    uint32_t n = 0u;
    uint32_t tries;
    (void)tpp_link_ev_nonce(l, &n);
    if (n == 0u || n == s->my_nonce || n == s->peer_nonce) {
        n = s->my_nonce + 1u; /* no source, or a value the spec forbids: a counter */
        for (tries = 0u;
             tries < 4u && (n == 0u || n == s->my_nonce || n == s->peer_nonce); tries++) {
            n++;
        }
    }
    s->my_nonce = n;
}

void tpp_link_hello_enter(tpp_link *l) {
    tpp_link_session *s = &l->session;
    s->state = (uint8_t)TPP_LINK_STATE_HELLO;
    s->peer_nonce = 0u;
    s->flags = (uint8_t)(s->flags | TPP_LINK_SF_HELLO_PENDING);
    s->hello_interval = (uint16_t)TPP_LINK_HELLO_FIRST_MS;
    s->hello_timer =
        tpp_link_now(l); /* due: the first HELLO of the attempt is the timer's own */
}

/** Forgets everything of a session: agreement, peer sizes, flags. The nonces stay (a
 * queued CLOSE still needs them). @param l the link */
static void forget(tpp_link *l) {
    tpp_link_session *s = &l->session;
    s->flags = (uint8_t)(s->flags & TPP_LINK_SF_IN_CALLBACK);
    s->flags2 =
        (uint8_t)(s->flags2 & (TPP_LINK_SF2_TRANSPORT_UP | TPP_LINK_SF2_LEAD_ZERO));
    s->peer_max_packet = 0u;
    s->peer_max_message = 0u;
    s->peer_names_count = 0u;
    s->agreed_m = 0u;
    s->agreed_version = 0u;
    s->peer_frag_window = 0u;
    s->peer_capabilities = 0u;
    s->tx_codec = -1;
    s->rx_codec = -1;
    s->hello_bits = 0u;
    s->absent_channel = 0u;
    s->absent_seq = 0u;
    s->incompatible_nonce = 0u;
    s->setup_timer = 0u;
}

int32_t tpp_link_session_lose(tpp_link *l, uint32_t cause) {
    int existed = has_session(l);
    TPP_LINK_TR_KEEP(l,
                     1); /* the events of the completions below carry the key of the
                            session that ends, though the nonces are renewed on the way */
    if (existed) { /* the session is over before the first completion runs: a send from a
                      callback answers NOT_OPEN, and is not wiped below */
        l->session.state = (uint8_t)((l->session.flags2 & TPP_LINK_SF2_TRANSPORT_UP) != 0u
                                         ? TPP_LINK_STATE_HELLO
                                         : TPP_LINK_STATE_CLOSED);
    }
    (void)tpp_link_callee_clear(
        l); /* every table is cleared, and the new state entered, before the first
               completion (spec.md section 8.7): */
    (void)tpp_link_chrx_clear(l); /* reply() from a completion finds no call, no timer of
                                     the old session is left */
    (void)tpp_link_chtx_clear(l); /* what a completion still needs (the result callbacks)
                                     stays kept as FAILED */
    (void)tpp_link_caller_clear(l);
    if (existed) {
        tpp_link_cnt_inc(l, TPP_LINK_C_SESSIONS_LOST);
    }
    forget(l);
#if TPP_LINK_SECURITY
    tpp_link_sec_clear(l, cause == 0u); /* the handshake, the keys, the counters and the
                                           replay window go (spec.md section 8.7); a local
                                           close keeps the send key for its CLOSE */
#endif
    if ((l->session.flags2 & TPP_LINK_SF2_TRANSPORT_UP) != 0u) {
        tpp_link_hello_renonce(l);
        tpp_link_hello_enter(l);
    } else {
        l->session.state = (uint8_t)TPP_LINK_STATE_CLOSED;
    }
    (void)tpp_link_msg_fail_all(l); /* completions first, then the event */
    (void)tpp_link_caller_fail(l);
    (void)tpp_link_ctl_ping_done(l, 0u, 1);
    if (existed && cause != 0u) {
        TPP_LINK_TR(l, TPP_LINK_TR_SESSION_LOST, .aux = cause);
        (void)tpp_link_ev_raise(l, TPP_LINK_EV_LOST, (int32_t)cause);
    }
    TPP_LINK_TR_KEEP(l, 0);
    return TPP_LINK_OK;
}

int32_t tpp_link_hello_up(tpp_link *l, uint32_t nonce) {
    tpp_link_session *s = &l->session;
    if (s->state != TPP_LINK_STATE_CLOSED) {
        return TPP_LINK_OK;
    }
    forget(l);
#if TPP_LINK_SECURITY
    tpp_link_sec_clear(
        l, 0); /* a CLOSE that was not taken is discarded, and its key with it */
#endif
    s->my_nonce = nonce;
    s->flags2 =
        (uint8_t)(s->flags2 | TPP_LINK_SF2_TRANSPORT_UP |
                  TPP_LINK_SF2_LEAD_ZERO); /* the first frame after up gets the 00 */
    tpp_link_hello_enter(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_hello_down(tpp_link *l) {
    tpp_link_session *s = &l->session;
    clear2(l, TPP_LINK_SF2_TRANSPORT_UP);
    if (has_session(l)) {
        (void)tpp_link_session_lose(
            l, TPP_LINK_LOST_TRANSPORT_DOWN); /* CLOSED: the transport is no longer up */
    } else {
        forget(l); /* HELLO or CLOSED: no session existed, nothing is reported */
#if TPP_LINK_SECURITY
        tpp_link_sec_clear(l, 0);
#endif
        s->state = (uint8_t)TPP_LINK_STATE_CLOSED;
    }
    s->flags = (uint8_t)(s->flags &
                         (uint8_t)~(TPP_LINK_SF_HELLO_PENDING |
                                    TPP_LINK_SF_CLOSE_PENDING)); /* no CLOSE is sent */
    return TPP_LINK_OK;
}

int32_t tpp_link_hello_close(tpp_link *l, uint32_t reason) {
    tpp_link_session *s = &l->session;
    if (s->state == TPP_LINK_STATE_CLOSED) {
        return TPP_LINK_OK; /* nothing to do; a CLOSE already queued stays the only one */
    }
    if (has_session(l)) {
        clear2(l, TPP_LINK_SF2_TRANSPORT_UP); /* the link is closed: it ends in CLOSED,
                                                 not HELLO */
        (void)tpp_link_session_lose(l, 0u);
        s->close_reason = (uint8_t)reason;
#if TPP_LINK_SECURITY
        if (tpp_link_sec_required(l) && !tpp_link_sec_keyed(l)) {
            return TPP_LINK_OK; /* a required side that is not keyed has no key to seal a
                                   CLOSE and sends none (spec.md section 8.5) */
        }
#endif
        s->flags = (uint8_t)((s->flags | TPP_LINK_SF_CLOSE_PENDING) &
                             (uint8_t)~TPP_LINK_SF_HELLO_PENDING);
        return TPP_LINK_OK;
    }
    clear2(l, TPP_LINK_SF2_TRANSPORT_UP); /* HELLO: CLOSED at once, nothing sent, nothing
                                             reported */
    forget(l);
#if TPP_LINK_SECURITY
    tpp_link_sec_clear(l, 0);
#endif
    s->flags = (uint8_t)(s->flags & (uint8_t)~TPP_LINK_SF_HELLO_PENDING);
    s->state = (uint8_t)TPP_LINK_STATE_CLOSED;
    return TPP_LINK_OK;
}
