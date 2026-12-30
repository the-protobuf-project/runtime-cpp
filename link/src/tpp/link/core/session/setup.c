// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/setup.c
 * The session layer, part two (a): my SETUP (spec.md section 8.5), the step to OPEN
 * (section 8.6), and the agreement of section 9: the names table and its prefix digests,
 * the codec of each direction. The peer's SETUP is read in setup_rx.c, the control
 * opcodes in setup_ctl.c.
 * @ingroup link_session */
#include "tpp/link/core/session/setup.h"

#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/session/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/session/setup_int.h"
#include "tpp/link/core/events/trace.h"

int32_t tpp_link_names_digest(const tpp_link *l, uint32_t k, uint32_t *digest) {
    const tpp_link_kept *kp = &l->kept;
    if (k > kp->names_count) {
        return TPP_LINK_E_NOT_FOUND;
    }
    if (k == 0u) {
        *digest = 0u; /* d(0) = 0 */
        return TPP_LINK_OK;
    }
    if (kp->names_prefix_digests != NULL) {
        *digest = kp->names_prefix_digests[k];
        return TPP_LINK_OK;
    }
    if (k ==
        kp->names_count) { /* a hand-written table has one digest, for the whole table */
        *digest = kp->names_digest;
        return TPP_LINK_OK;
    }
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_names_check(const tpp_link *l, uint32_t id) {
    return (id >= (uint32_t)TPP_LINK_FIRST_ID &&
            id - (uint32_t)TPP_LINK_FIRST_ID < (uint32_t)l->session.agreed_m)
               ? TPP_LINK_OK
               : TPP_LINK_E_UNKNOWN_ID;
}

void tpp_link_names_pick(const tpp_link *l, uint32_t *k, uint32_t *digest) {
    uint32_t n = l->kept.names_count;
    uint32_t m = n < l->session.peer_names_count ? n : l->session.peer_names_count;
    *k = 0u;
    *digest = 0u;
    if (m == 0u) { /* with m = 0 every table sends k = 0 and digest 0 */
        return;
    }
    if (tpp_link_names_digest(l, m, digest) == TPP_LINK_OK) {
        *k = m; /* k = min(own n, peer n) when this side has a digest for it */
    } else if (tpp_link_names_digest(l, n, digest) == TPP_LINK_OK) {
        *k = n;
    }
}

/** Writes one TLV header and returns the offset after it. @param out the payload buffer
 * @param at the offset of the header @param type the TLV type @param length the value
 * length @return the offset after the header */
static uint32_t tlv(uint8_t *out, uint32_t at, uint32_t type, uint32_t length) {
    out[at] = (uint8_t)type;
    out[at + 1u] = (uint8_t)length;
    return at + 2u;
}

/** Writes v as 4 little-endian bytes at out[at]. @param out the payload buffer @param at
 * the offset @param v the value */
static void put32(uint8_t *out, uint32_t at, uint32_t v) {
    uint32_t i;
    for (i = 0u; i < 4u; i++) {
        out[at + i] = (uint8_t)(v >> (8u * i));
    }
}

int32_t tpp_link_setup_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    uint32_t k = 0u;
    uint32_t d = 0u;
    uint32_t at = 0u;
    uint32_t n = l->kept.codecs_len;
    if (cap < 16u + n ||
        cap < (uint32_t)TPP_LINK_CH0_BYTES) { /* the 64-byte buffer of channel 0 is always
                                                 given */
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    tpp_link_names_pick(l, &k, &d);
    at = tlv(out, at, 0x01u, 6u); /* NAMES: k u16, digest u32 */
    out[at++] = (uint8_t)(k & 0xFFu);
    out[at++] = (uint8_t)(k >> 8);
    put32(out, at, d);
    at += 4u;
    at = tlv(out, at, 0x02u, 4u); /* SCHEMA: digest u32 */
    put32(out, at, l->kept.schema_digest);
    at += 4u;
    at = tlv(out, at, 0x03u, n); /* CODECS: most preferred first */
    memcpy(&out[at], l->kept.codecs, n);
    *len = at + n;
    return TPP_LINK_OK;
}

int32_t tpp_link_setup_queue(tpp_link *l) {
    uint8_t buf[TPP_LINK_CH0_BYTES];
    tpp_link_tx_req r;
    uint32_t len = 0u;
    uint32_t slot = 0u;
    if (tpp_link_setup_build(l, buf, (uint32_t)sizeof buf, &len) != TPP_LINK_OK) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memset(&r, 0, sizeof r);
    r.payload = buf;
    r.payload_len = len;
    r.channel = 0u;
    r.kind = (uint8_t)TPP_LINK_OP_SETUP;
    r.ackreq = 1u;
    return tpp_link_chtx_queue(l, &r,
                               &slot); /* channel 0 has its own slot: never WOULD_BLOCK */
}

void tpp_link_setup_check_open(tpp_link *l) {
    tpp_link_session *s = &l->session;
    if (s->state == TPP_LINK_STATE_ESTABLISHED &&
        (s->flags & TPP_LINK_SF_SETUP_ACKED) != 0u &&
        (s->flags & TPP_LINK_SF_SETUP_RCVD) != 0u) {
        s->state = (uint8_t)TPP_LINK_STATE_OPEN;
        tpp_link_cnt_inc(l, TPP_LINK_C_SESSIONS_OPENED);
        TPP_LINK_TR(l, TPP_LINK_TR_SESSION_OPEN, .aux = s->agreed_m);
        (void)tpp_link_ev_raise(l, TPP_LINK_EV_OPEN, (int32_t)s->agreed_m);
    }
}

int32_t tpp_link_setup_refused(tpp_link *l, uint32_t status) {
    tpp_link_session *s = &l->session;
    if (tpp_link_setup_seen(l) || (status != (uint32_t)TPP_LINK_AS_TOO_LARGE &&
                                   status != (uint32_t)TPP_LINK_AS_UNSUPPORTED &&
                                   status != (uint32_t)TPP_LINK_AS_MALFORMED)) {
        return TPP_LINK_E_BAD_STATE;
    }
    s->flags =
        (uint8_t)(s->flags | TPP_LINK_SF_SETUP_REFUSED); /* stops setup_timeout; the
                                                            application decides */
    s->hello_bits = (uint8_t)(s->hello_bits |
                              TPP_LINK_HB_PEER_REFUSED); /* the peer's SETUP is done:
                                                            another one is UNSUPPORTED */
    (void)tpp_link_ev_raise(l, TPP_LINK_EV_NOT_OPEN, (int32_t)status);
    return TPP_LINK_OK;
}

int tpp_link_setup_seen(const tpp_link *l) {
    return (l->session.flags & TPP_LINK_SF_SETUP_RCVD) != 0u ||
           (l->session.hello_bits & TPP_LINK_HB_PEER_REFUSED) != 0u;
}

int32_t tpp_link_setup_acked(tpp_link *l, uint32_t status) {
    tpp_link_session *s = &l->session;
    if (s->state != TPP_LINK_STATE_ESTABLISHED && s->state != TPP_LINK_STATE_OPEN) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (status == (uint32_t)TPP_LINK_AS_OK) {
        s->flags = (uint8_t)(s->flags | TPP_LINK_SF_SETUP_ACKED);
        tpp_link_setup_check_open(l);
    } else if (status == (uint32_t)TPP_LINK_AS_TOO_LARGE ||
               status == (uint32_t)TPP_LINK_AS_UNSUPPORTED ||
               status == (uint32_t)TPP_LINK_AS_MALFORMED) {
        s->flags = (uint8_t)(s->flags | TPP_LINK_SF_SETUP_REFUSED);
        (void)tpp_link_ev_raise(l, TPP_LINK_EV_NOT_OPEN, (int32_t)status);
    }
    return TPP_LINK_OK;
}

/** The first id of list a that list b also holds (the codec of the direction from a's
 * side to b's side); -1 when there is none. @param a the first list @param alen the bytes
 * at a @param b the second list @param blen the bytes at b @return the codec id, or -1 */
static int16_t first_common(const uint8_t *a, uint32_t alen, const uint8_t *b,
                            uint32_t blen) {
    uint32_t i, j;
    for (i = 0u; i < alen; i++) {
        for (j = 0u; j < blen; j++) {
            if (a[i] == b[j]) {
                return (int16_t)a[i];
            }
        }
    }
    return -1;
}

int32_t tpp_link_codec_pick(tpp_link *l, const uint8_t *peer, uint32_t peer_len) {
    tpp_link_session *s = &l->session;
    s->tx_codec = first_common(l->kept.codecs, l->kept.codecs_len, peer,
                               peer_len); /* I send with my first id that the peer has */
    s->rx_codec = first_common(
        peer, peer_len, l->kept.codecs,
        l->kept.codecs_len); /* the peer sends with its first id that I have */
    return s->tx_codec < 0 ? TPP_LINK_E_NO_CODEC : TPP_LINK_OK;
}

int32_t tpp_link_codec_check(const tpp_link *l, uint32_t payload_len) {
    return (l->session.tx_codec < 0 && payload_len > 0u) ? TPP_LINK_E_NO_CODEC
                                                         : TPP_LINK_OK;
}
