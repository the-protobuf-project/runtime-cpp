// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/sec_rx.c
 * The receiver of spec.md section 3.7: checks 3 to 7 of a SEALED packet (keys, length,
 * the replay window, the tag, the mark) and the PLAIN rule for a packet that arrived
 * plain. The replay window is RFC 4303 section 3.4.3 with a 64-bit map: the state changes
 * only after the tag was verified.
 * @ingroup link_security */
#include "tpp/link/security/sec_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

/** The counter c may be accepted: nothing was accepted yet, or c is above hi, or it is
 * inside the window and its bit is clear. @param s the security state @param c the
 * counter @return 1 when it may be accepted, else 0 */
static int fresh(const tpp_link_sec *s, uint32_t c) {
    uint32_t k;
    if ((s->flags & TPP_LINK_SECF_SEEN) == 0u || c > s->replay_hi) {
        return 1;
    }
    if (c == s->replay_hi || s->replay_hi - c > 64u) {
        return 0; /* the highest, or below hi - 64 */
    }
    k = s->replay_hi - c - 1u; /* bit k says that hi - 1 - k was accepted */
    return (s->replay_map[k >> 5] & (1u << (k & 31u))) == 0u;
}

/** Marks c as seen: above hi the bits move up by c - hi and the bit of the old hi is set;
 * inside the window the bit of c is set. @param s the security state @param c the counter
 */
static void mark(tpp_link_sec *s, uint32_t c) {
    uint32_t d, k;
    if ((s->flags & TPP_LINK_SECF_SEEN) == 0u) {
        s->flags = (uint16_t)(s->flags | TPP_LINK_SECF_SEEN);
        s->replay_hi = c;
        s->replay_map[0] = 0u;
        s->replay_map[1] = 0u;
    } else if (c > s->replay_hi) {
        d = c - s->replay_hi;
        if (d > 64u) { /* everything, the old hi included, leaves the window */
            s->replay_map[0] = 0u;
            s->replay_map[1] = 0u;
        } else {
            for (k = 0u; k < d; k++) { /* one step at a time keeps the code small and the
                                          64-bit shifts out of it */
                s->replay_map[1] = (s->replay_map[1] << 1) | (s->replay_map[0] >> 31);
                s->replay_map[0] =
                    (s->replay_map[0] << 1) |
                    (k == 0u ? 1u : 0u); /* the first step sets the bit of the old hi:
                                            after d steps it is bit d - 1 */
            }
        }
        s->replay_hi = c;
    } else {
        k = s->replay_hi - c - 1u;
        s->replay_map[k >> 5] |= 1u << (k & 31u);
    }
}

int32_t tpp_link_sec_open(tpp_link *l, const uint8_t *unit, uint32_t n,
                          const uint8_t **inner, uint32_t *inner_len) {
    tpp_link_sec *s = &l->sec;
    uint8_t nonce[TPP_LINK_NONCE_BYTES];
    uint32_t c;
    if (!tpp_link_sec_keyed(l)) { /* check 3 */
        tpp_link_cnt_inc(l, TPP_LINK_C_NO_KEYS);
        return TPP_LINK_E_BAD_STATE;
    }
    if (n < 24u) { /* check 4 */
        tpp_link_cnt_inc(l, TPP_LINK_C_TRUNCATED);
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = (uint32_t)unit[1] | ((uint32_t)unit[2] << 8) | ((uint32_t)unit[3] << 16) |
        ((uint32_t)unit[4] << 24);
    if (!fresh(s, c)) { /* check 5 */
        tpp_link_cnt_inc(l, TPP_LINK_C_REPLAY);
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_link_noise_nonce((uint64_t)c, nonce);
    if (s->crypto->open(s->crypto->user, s->u.k.recv, nonce, NULL, 0u, &unit[5],
                        n - TPP_LINK_SEAL_BYTES,
                        s->scratch) != TPP_LINK_CRYPTO_OK) { /* check 6 */
        tpp_link_cnt_inc(l, TPP_LINK_C_AUTH);
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    mark(s, c); /* check 7: the replay state changes here and never before the tag was
                   verified */
    *inner = s->scratch;
    *inner_len = n - TPP_LINK_SEAL_BYTES;
    return TPP_LINK_OK;
}

/** True when the message in flight on channel 0 is this side's own SECURE message and the
 * ACK p is for its seq. @param l the link @param p the ACK @return 1 when it is, else 0
 */
static int own_secure_acked(const tpp_link *l, const tpp_link_pkt *p) {
    const tpp_link_channel *c0 = tpp_link_chan_c(l, 0u);
    const tpp_link_tx_slot *t = tpp_link_txs_c(l, 0u);
    return c0->if_state != (uint8_t)TPP_LINK_IF_IDLE &&
           t->state != (uint8_t)TPP_LINK_TS_FREE &&
           (t->kind_flags & 15u) == (uint8_t)TPP_LINK_OP_SECURE && p->seq == c0->if_seq;
}

int tpp_link_sec_plain_ok(const tpp_link *l, const tpp_link_pkt *p) {
    const tpp_link_channel *c0 = tpp_link_chan_c(l, 0u);
    const int data = p->type == (uint8_t)TPP_LINK_PT_DATA;
    if (p->channel != 0u) {
        return 0;
    }
    if (!tpp_link_sec_keyed(
            l)) { /* not keyed: a SECURE message, or an ACK of channel 0 */
        return data ? p->kind == (uint8_t)TPP_LINK_OP_SECURE : 1;
    }
    if (data) { /* keyed: only the d = 255 copy of a SECURE message that was already
                   answered, and only when the note says that the last message was one */
        return p->kind == (uint8_t)TPP_LINK_OP_SECURE &&
               (p->flags & TPP_LINK_PF_ACKREQ) != 0u &&
               (uint8_t)(p->seq - c0->rcv_expected) == 255u &&
               (l->sec.flags & TPP_LINK_SECF_NOTE) != 0u;
    }
    return own_secure_acked(l, p);
}

#endif /* TPP_LINK_SECURITY */
