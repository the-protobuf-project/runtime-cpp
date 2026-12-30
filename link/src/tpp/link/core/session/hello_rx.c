// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/hello_rx.c
 * The HELLO rules of spec.md section 8.2, step by step (symmetric: there is no
 * initiator), the stray rule, the HELLO repeat timer and the setup timeout, and the
 * earliest session timer.
 * @ingroup link_session */
#include "tpp/link/core/session/hello.h"

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/security/sec.h"

/** True when a session exists: ESTABLISHED or OPEN. @param l the link @return 1 in
 * ESTABLISHED or OPEN, else 0 */
static int has_session(const tpp_link *l) {
    return l->session.state == TPP_LINK_STATE_ESTABLISHED ||
           l->session.state == TPP_LINK_STATE_OPEN;
}

/** Marks a HELLO pending. @param l the link */
static void want_hello(tpp_link *l) {
    l->session.flags = (uint8_t)(l->session.flags | TPP_LINK_SF_HELLO_PENDING);
}

/** True when the limit of 100 ms allows another HELLO: none was taken yet, or 100 ms or
 * more (exactly 100 too) have passed since. @param l the link @return 1 when a HELLO may
 * be taken now, else 0 */
static int gap_ok(const tpp_link *l) {
    const tpp_link_session *s = &l->session;
    return (s->flags2 & TPP_LINK_SF2_HELLO_TAKEN) == 0u ||
           tpp_link_time_since(tpp_link_now(l), s->hello_last_taken,
                               (uint32_t)TPP_LINK_HELLO_GAP_MS);
}

/** Reply rule (step 5) in ESTABLISHED and OPEN: a HELLO unless it has E = 1 and echoes my
 * nonce; limited to one per 100 ms. @param l the link @param h the HELLO that arrived */
static void reply_limited(tpp_link *l, const tpp_link_pkt *h) {
    int echoed = (h->flags & TPP_LINK_PF_E) != 0u && h->echo_nonce == l->session.my_nonce;
    if (!echoed && gap_ok(l)) {
        want_hello(l);
    }
}

/** Entering ESTABLISHED (step 3): the sizes were recorded; queue my SETUP, start
 * setup_timeout, one HELLO whatever the limit. @param l the link */
static void establish(tpp_link *l) {
    tpp_link_session *s = &l->session;
    s->state = (uint8_t)TPP_LINK_STATE_ESTABLISHED;
    s->flags2 =
        (uint8_t)(s->flags2 &
                  (uint8_t)~TPP_LINK_SF2_HELLO_TAKEN); /* the limit counts from the HELLO
                                                          taken in ESTABLISHED */
    s->hello_bits = 0u;
    s->setup_timer = tpp_link_now(l) + l->kept.setup_timeout_ms;
#if TPP_LINK_SECURITY
    if (tpp_link_sec_required(l)) {
        tpp_link_sec_established(l); /* the handshake of spec.md section 10.3 replaces
                                        "queue my SETUP" (section 8.2 step 3) */
    } else
#endif
    {
        (void)tpp_link_setup_queue(l);
    }
    want_hello(l);
}

/** Step 3 in state HELLO: version check, then record the peer and maybe become
 * ESTABLISHED, then the reply rule (unlimited in HELLO). @param l the link @param h the
 * HELLO that arrived */
static void in_hello(tpp_link *l, const tpp_link_pkt *h) {
    tpp_link_session *s = &l->session;
    uint32_t low = (uint32_t)(h->versions & 15u); /* the highest is at least the lowest,
                                                     and this side speaks v1 only */
    if (low > 1u) { /* agreed = min(1, highest) = 1 is below the larger lowest: no common
                       version */
        if (s->incompatible_nonce != h->my_nonce) { /* told once, answered once per nonce;
                                                       the schedule is not touched */
            s->incompatible_nonce = h->my_nonce;
            (void)tpp_link_ev_raise(l, TPP_LINK_EV_INCOMPATIBLE, 0);
            want_hello(l);
        }
        return;
    }
    s->agreed_version = 1u; /* min(1, highest) with highest >= lowest = 1 */
    s->peer_nonce = h->my_nonce;
    s->peer_max_packet = h->max_packet;
    s->peer_max_message = h->max_message;
    s->peer_frag_window = h->frag_window;
    s->peer_capabilities =
        (uint8_t)(h->capabilities &
                  (TPP_LINK_STREAMING
                       ? 0xF1u
                       : 1u)); /* RELIABLE, and the peer's stream_window in bits 7-4 */
    s->peer_names_count = h->names_count;
#if TPP_LINK_SECURITY
    if (tpp_link_sec_required(l)) {
        tpp_link_sec_peer(l, h); /* the prologue binds the HELLO fields as received */
    }
#endif
    s->flags2 =
        (uint8_t)((s->flags2 & (uint8_t)~TPP_LINK_SF2_PEER_RELIABLE) |
                  ((h->capabilities & 1u) != 0u ? TPP_LINK_SF2_PEER_RELIABLE : 0u));
    if (h->echo_nonce == s->my_nonce) {
        establish(l);
        return;
    }
    want_hello(l); /* E = 0, or my nonce not echoed: the answer is a HELLO */
}

int32_t tpp_link_hello_packet(tpp_link *l, const tpp_link_pkt *h) {
    tpp_link_session *s = &l->session;
    if (h->my_nonce == s->my_nonce) { /* step 1: my own nonce, in every state */
        tpp_link_cnt_inc(l, TPP_LINK_C_BAD_HELLO);
        if (s->state == TPP_LINK_STATE_HELLO) {
            tpp_link_hello_renonce(
                l); /* carried by the next timer-driven HELLO; no HELLO now */
        }
        return TPP_LINK_OK;
    }
    if (has_session(l) && h->my_nonce != s->peer_nonce) { /* step 2: restart test */
        if (h->echo_nonce != s->my_nonce) { /* 2(b): a stale HELLO, or a peer that has not
                                               seen my nonce yet */
            if (gap_ok(l)) {
                want_hello(l);
            }
            return TPP_LINK_OK;
        }
        (void)tpp_link_session_lose(
            l, TPP_LINK_LOST_PEER_RESTART); /* 2(a): the peer restarted; go on as in state
                                               HELLO */
    }
    if (s->state == TPP_LINK_STATE_HELLO) {
        in_hello(l, h);
    } else if (has_session(l)) {
        reply_limited(
            l, h); /* step 4: the same peer nonce records nothing; the reply rule only */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_hello_stray(tpp_link *l) {
    if (l->session.state != TPP_LINK_STATE_HELLO) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (gap_ok(l)) { /* the limit counts stray-caused HELLOs only */
        want_hello(l);
        l->session.hello_bits = (uint8_t)(l->session.hello_bits | TPP_LINK_HB_STRAY);
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_hello_timer(tpp_link *l) {
    tpp_link_session *s = &l->session;
    if (s->state != TPP_LINK_STATE_HELLO ||
        (s->flags & TPP_LINK_SF_HELLO_PENDING) != 0u ||
        !tpp_link_time_due(tpp_link_now(l), s->hello_timer)) {
        return TPP_LINK_E_NOT_FOUND;
    }
    want_hello(l); /* the timer stays due until this HELLO is taken, which then starts the
                      next interval */
    return TPP_LINK_OK;
}

int32_t tpp_link_session_deadline(const tpp_link *l, uint32_t *when) {
    const tpp_link_session *s = &l->session;
    if (s->state == TPP_LINK_STATE_HELLO &&
        ((s->flags & TPP_LINK_SF_HELLO_PENDING) == 0u ||
         !tpp_link_time_due(tpp_link_now(l), s->hello_timer))) {
        *when = s->hello_timer; /* hidden only while a HELLO that the schedule asked for
                                   waits (due timer); a reply or stray HELLO leaves it */
        return TPP_LINK_OK;
    }
    if (s->state == TPP_LINK_STATE_ESTABLISHED &&
        (s->flags & TPP_LINK_SF_SETUP_REFUSED) == 0u) {
        *when = s->setup_timer; /* from ESTABLISHED until OPEN; a refused SETUP stops it
                                   (spec.md section 8.6) */
        return TPP_LINK_OK;
    }
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_session_expire(tpp_link *l) {
    uint32_t when;
    if (tpp_link_session_deadline(l, &when) != TPP_LINK_OK ||
        !tpp_link_time_due(tpp_link_now(l), when)) {
        return TPP_LINK_E_NOT_FOUND;
    }
    if (l->session.state == TPP_LINK_STATE_HELLO) {
        return tpp_link_hello_timer(l);
    }
    return tpp_link_session_lose(l, TPP_LINK_LOST_SETUP_TIMEOUT);
}
