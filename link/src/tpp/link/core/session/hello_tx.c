// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/hello_tx.c
 * The packets of the session layer that the scheduler takes: the pending HELLO (built at
 * the moment it is taken, spec.md section 8.2) and the queued local CLOSE (section 8.5).
 * @ingroup link_session */
#include "tpp/link/core/session/hello.h"

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/security/sec.h"

/** The one link version this core speaks, as the versions byte of a HELLO: highest 1 in
 * bits 7-4, lowest 1 in bits 3-0. */
#define HELLO_VERSIONS 0x11u

/** The capabilities byte of this side's HELLO: bit 0 RELIABLE, bit 1 SECURE (a required
 * side), bits 7-4 the stream window (spec.md section 3.4). @param l the link @return the
 * capabilities byte */
static uint32_t capabilities(const tpp_link *l) {
    return ((l->kept.transport_flags & TPP_LINK_T_RELIABLE) != 0u ? 1u : 0u) |
           (TPP_LINK_STREAMING ? (uint32_t)l->kept.stream_window << 4 : 0u) |
           (tpp_link_sec_required(l) ? 2u : 0u);
}

#if TPP_LINK_SECURITY
void tpp_link_hello_own(const tpp_link *l, uint8_t out[9]) {
    out[0] = (uint8_t)HELLO_VERSIONS;
    out[1] = (uint8_t)(l->kept.max_packet & 0xFFu);
    out[2] = (uint8_t)(l->kept.max_packet >> 8);
    out[3] = (uint8_t)(l->kept.max_message & 0xFFu);
    out[4] = (uint8_t)(l->kept.max_message >> 8);
    out[5] = l->kept.frag_window;
    out[6] = (uint8_t)capabilities(l);
    out[7] = (uint8_t)(l->kept.names_count & 0xFFu);
    out[8] = (uint8_t)(l->kept.names_count >> 8);
}
#endif

int32_t tpp_link_hello_pending(const tpp_link *l) {
    const tpp_link_session *s = &l->session;
    return (s->state != TPP_LINK_STATE_CLOSED &&
            (s->flags & TPP_LINK_SF_HELLO_PENDING) != 0u)
               ? TPP_LINK_OK
               : TPP_LINK_E_NOT_FOUND;
}

/** The HELLO is taken: its pending flag is cleared and the schedule notes the time (the
 * rules of the header of hello.h). @param l the link */
static void taken(tpp_link *l) {
    tpp_link_session *s = &l->session;
    uint32_t now = tpp_link_now(l);
    s->flags = (uint8_t)(s->flags & (uint8_t)~TPP_LINK_SF_HELLO_PENDING);
    if (s->state == TPP_LINK_STATE_HELLO) {
        if ((s->hello_bits & TPP_LINK_HB_STRAY) !=
            0u) { /* the stray limit counts stray-caused HELLOs only */
            s->hello_last_taken = now;
            s->flags2 = (uint8_t)(s->flags2 | TPP_LINK_SF2_HELLO_TAKEN);
        }
        if (tpp_link_time_due(now, s->hello_timer)) { /* this is the timer's HELLO: the
                                                         next interval counts from now */
            s->hello_timer = now + s->hello_interval;
            s->hello_interval =
                (uint16_t)(s->hello_interval >= (uint16_t)(TPP_LINK_HELLO_CAP_MS / 2)
                               ? TPP_LINK_HELLO_CAP_MS
                               : s->hello_interval * 2);
        }
    } else {
        s->hello_last_taken = now;
        s->flags2 = (uint8_t)(s->flags2 | TPP_LINK_SF2_HELLO_TAKEN);
    }
    s->hello_bits = (uint8_t)(s->hello_bits & (uint8_t)~TPP_LINK_HB_STRAY);
}

int32_t tpp_link_hello_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    const tpp_link_session *s = &l->session;
    tpp_link_pkt p;
    int32_t rc;
    memset(&p, 0, sizeof p);
    p.flags = (s->state == TPP_LINK_STATE_ESTABLISHED || s->state == TPP_LINK_STATE_OPEN)
                  ? (uint8_t)TPP_LINK_PF_E
                  : 0u;
    p.versions = (uint8_t)HELLO_VERSIONS;
    p.my_nonce = s->my_nonce;
    p.echo_nonce = s->peer_nonce; /* 0 while the peer nonce is unknown */
    p.max_packet = l->kept.max_packet;
    p.max_message = l->kept.max_message;
    p.frag_window = l->kept.frag_window;
    p.capabilities = (uint8_t)capabilities(l);
    p.names_count = l->kept.names_count;
    rc = tpp_link_pkt_put_hello(&p, out, cap, len);
    if (rc == TPP_LINK_OK) {
        taken(l);
    }
    return rc;
}

int32_t tpp_link_hello_build_close(tpp_link *l, uint8_t *out, uint32_t cap,
                                   uint32_t *len) {
    tpp_link_session *s = &l->session;
    tpp_link_channel *c0 = tpp_link_chan(l, 0u);
    uint8_t reason = s->close_reason;
    tpp_link_pkt p;
    int32_t rc;
    if ((s->flags & TPP_LINK_SF_CLOSE_PENDING) == 0u) {
        return TPP_LINK_E_NOT_FOUND;
    }
    memset(&p, 0, sizeof p);
    p.channel = 0u;
    p.kind = (uint8_t)TPP_LINK_OP_CLOSE;
    p.seq = c0->snd_next_be; /* best effort, so no ACKREQ and no FRAG */
    p.body = &reason;
    p.body_len = 1u;
    rc = tpp_link_pkt_put_data(&p, NULL, out, cap, len);
    if (rc == TPP_LINK_OK) {
        s->flags = (uint8_t)(s->flags & (uint8_t)~TPP_LINK_SF_CLOSE_PENDING);
        c0->snd_next_be = (uint8_t)(c0->snd_next_be + 1u);
    }
    return rc;
}
