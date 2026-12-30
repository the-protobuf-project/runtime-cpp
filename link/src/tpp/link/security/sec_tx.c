// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/sec_tx.c
 * The sender of spec.md section 3.7: which packets stay plain (a HELLO and the packets of
 * the handshake) and the sealing of every other packet of a keyed side, in place, with
 * the next counter. A required side never sends anything else plain.
 * @ingroup link_security */
#include "tpp/link/security/sec_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

/** What classify says a built packet is. */
enum {
    PLAIN_NOT = 0,    /**< another packet: sealed by a keyed side */
    PLAIN_HELLO = 1,  /**< a HELLO */
    PLAIN_SECURE = 2, /**< a SECURE message (channel 0, kind 3) */
    PLAIN_ACK0 = 3    /**< an ACK of channel 0 */
};

/** What a built packet is, for the rule of spec.md section 3.7: a HELLO, a SECURE
 * message, an ACK of channel 0 (with its progress bit), or another packet. @param l the
 * link @param p the built packet @return PLAIN_HELLO, PLAIN_SECURE, PLAIN_ACK0 or
 * PLAIN_NOT */
static int classify(const tpp_link *l, const uint8_t *p) {
    const uint32_t type = (uint32_t)((p[0] >> 4) & 3u);
    if (type == (uint32_t)TPP_LINK_PT_HELLO) {
        return PLAIN_HELLO;
    }
    if (type == (uint32_t)TPP_LINK_PT_DATA) {
        return (p[1] == (uint8_t)TPP_LINK_OP_SECURE) ? PLAIN_SECURE
                                                     : PLAIN_NOT; /* channel 0, kind 3 */
    }
    (void)l;
    return (p[1] >> 4) == 0u ? PLAIN_ACK0 : PLAIN_NOT;
}

/** An ACK of channel 0 is plain when it answers a SECURE message: a final ACK by the
 * note, a progress ACK when the channel 0 slot holds one (spec.md section 3.7). @param l
 * the link @param p the built ACK @return 1 when it goes out plain, else 0 */
static int ack_is_plain(const tpp_link *l, const uint8_t *p) {
    if ((p[0] & (uint8_t)TPP_LINK_PF_PROGRESS) != 0u) {
        const tpp_link_rx_slot *r = tpp_link_rxs_c(l, 0u);
        return r->state == (uint8_t)TPP_LINK_RS_FILLING &&
               r->kind == (uint8_t)TPP_LINK_OP_SECURE;
    }
    return (l->sec.flags & TPP_LINK_SECF_NOTE) != 0u;
}

int32_t tpp_link_sec_out(tpp_link *l, uint8_t *buf, uint32_t room, uint32_t *len) {
    tpp_link_sec *s = &l->sec;
    const int kind = classify(l, buf);
    uint8_t nonce[TPP_LINK_NONCE_BYTES];
    uint32_t n = *len;
    if (kind == PLAIN_SECURE && (s->flags & TPP_LINK_SECF_INITIATOR) != 0u) {
        s->flags =
            (uint16_t)(s->flags |
                       TPP_LINK_SECF_SENT1); /* the initiator has taken a packet of its
                                                message 1: message 2 is now expected */
    }
    if (!tpp_link_sec_keyed(l)) { /* sends only a HELLO, SECURE messages and ACKs of
                                     channel 0 (spec.md section 3.7) */
        return kind != PLAIN_NOT ? TPP_LINK_OK : TPP_LINK_E_NOT_FOUND;
    }
    if (kind == PLAIN_HELLO || kind == PLAIN_SECURE ||
        (kind == PLAIN_ACK0 && ack_is_plain(l, buf))) {
        return TPP_LINK_OK;
    }
    if (s->send_ctr == 0xFFFFFFFFu || n > room ||
        room - n < TPP_LINK_SEAL_BYTES) { /* the counter FFFFFFFF is never used: the
                                             session is lost (cause SECURITY) */
        return TPP_LINK_E_BAD_STATE;
    }
    memmove(&buf[5], buf, n);
    buf[0] = (uint8_t)TPP_LINK_SEAL_CONTROL;
    buf[1] = (uint8_t)(s->send_ctr & 0xFFu);
    buf[2] = (uint8_t)((s->send_ctr >> 8) & 0xFFu);
    buf[3] = (uint8_t)((s->send_ctr >> 16) & 0xFFu);
    buf[4] = (uint8_t)(s->send_ctr >> 24);
    tpp_link_noise_nonce((uint64_t)s->send_ctr, nonce);
    if (s->crypto->seal(s->crypto->user, s->u.k.send, nonce, NULL, 0u, &buf[5], n,
                        &buf[5]) != TPP_LINK_CRYPTO_OK) {
        return TPP_LINK_E_BAD_STATE; /* never plain: the session is lost */
    }
    s->send_ctr++;
    *len = n + TPP_LINK_SEAL_BYTES;
    if (l->session.state == TPP_LINK_STATE_CLOSED) {
        tpp_link_sec_clear(
            l, 0); /* the CLOSE of a local close was the last packet: the keys go */
    }
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_SECURITY */
