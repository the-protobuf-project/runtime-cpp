// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/setup_rx.c
 * The session layer, part two (b): the peer's SETUP (spec.md section 8.5): the TLV scan,
 * where the first failure decides, then the agreement of section 9 and the events in the
 * order NAMES_DIFFER, SCHEMAS_DIFFER, NO_COMMON_CODEC, OPEN.
 * @ingroup link_session */
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/core/session/setup_int.h"

/** What the scan found in a SETUP: the values of the three v1 TLVs. */
typedef struct setup_tlvs {
    /** @{ */ uint32_t names_k, names_digest, schema;
    /**< NAMES: the count and its digest; SCHEMA: the digest */ /** @} */
    const uint8_t *codecs; /**< CODECS: the list, inside the payload; NULL when absent */
    uint32_t codecs_len;   /**< the bytes at codecs */
} setup_tlvs;

/** Reads a little-endian value of n bytes at p. @param p the bytes @param n the byte
 * count @return the value */
static uint32_t le(const uint8_t *p, uint32_t n) {
    uint32_t v = 0u;
    uint32_t i;
    for (i = 0u; i < n; i++) {
        v |= (uint32_t)p[i] << (8u * i);
    }
    return v;
}

/** Takes the v1 TLV of type t (1..3) with value v of n bytes; false when it is repeated,
 * out of order or has the wrong length. @param out the values found so far @param seen
 * the last v1 type taken, updated @param t the TLV type @param v the value bytes @param n
 * the bytes at v @return 1 when taken, 0 otherwise */
static int take_v1(setup_tlvs *out, uint32_t *seen, uint32_t t, const uint8_t *v,
                   uint32_t n) {
    if (t <= *seen) { /* the v1 types appear once each and in the order 1, 2, 3 */
        return 0;
    }
    if (t == 1u && n == 6u) {
        out->names_k = le(v, 2u);
        out->names_digest = le(&v[2], 4u);
    } else if (t == 2u && n == 4u) {
        out->schema = le(v, 4u);
    } else if (t == 3u && n >= 1u && n <= 8u) {
        out->codecs = v;
        out->codecs_len = n;
    } else {
        return 0;
    }
    *seen = t;
    return 1;
}

/** Scans the TLVs left to right; the status of the first failure, else OK. @param p the
 * SETUP payload @param len the bytes at p @param out receives the values @return the
 * final ACK status */
static uint32_t scan(const uint8_t *p, uint32_t len, setup_tlvs *out) {
    uint32_t at = 0u;
    uint32_t seen = 0u;
    memset(out, 0, sizeof *out);
    while (at < len) {
        uint32_t t, n;
        if (len - at < 2u || (uint32_t)p[at + 1u] > len - at - 2u) {
            return (uint32_t)TPP_LINK_AS_MALFORMED; /* fewer than 2 bytes remain, or the
                                                       length runs past the end */
        }
        t = p[at];
        n = p[at + 1u];
        if (t >= 1u && t <= 3u) {
            if (!take_v1(out, &seen, t, &p[at + 2u], n)) {
                return (uint32_t)TPP_LINK_AS_MALFORMED;
            }
        } else if (t >= 0x80u) {
            return (uint32_t)
                TPP_LINK_AS_UNSUPPORTED; /* a critical TLV this version does not know */
        } /* any other type below 0x80 is skipped */
        at += 2u + n;
    }
    return seen == 3u ? (uint32_t)TPP_LINK_AS_OK
                      : (uint32_t)TPP_LINK_AS_MALFORMED; /* a v1 type is missing */
}

int32_t tpp_link_setup_receive(tpp_link *l, const uint8_t *payload, uint32_t len,
                               uint32_t *status) {
    tpp_link_session *s = &l->session;
    setup_tlvs t;
    uint32_t m, mine = 0u;
    if (payload == NULL || status == NULL || len > (uint32_t)TPP_LINK_CH0_BYTES) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_link_setup_seen(l)) {
        *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED; /* a second SETUP in the session */
        return TPP_LINK_OK;
    }
    *status = scan(payload, len, &t);
    if (*status != (uint32_t)TPP_LINK_AS_OK) {
        return TPP_LINK_OK;
    }
    m = l->kept.names_count < s->peer_names_count ? l->kept.names_count
                                                  : s->peer_names_count;
    s->flags =
        (uint8_t)(s->flags & (uint8_t)~(TPP_LINK_SF_NAMES_OK | TPP_LINK_SF_SCHEMA_OK));
    s->agreed_m = 0u;
    if (m > 0u) { /* with m = 0 nothing is agreed and nothing is reported */
        if (tpp_link_names_digest(l, m, &mine) == TPP_LINK_OK && t.names_k == m &&
            t.names_digest == mine) {
            s->agreed_m = (uint16_t)m;
            s->flags = (uint8_t)(s->flags | TPP_LINK_SF_NAMES_OK);
        } else {
            (void)tpp_link_ev_raise(l, TPP_LINK_EV_NAMES_DIFFER, 0);
        }
    }
    if (t.schema == l->kept.schema_digest) {
        s->flags = (uint8_t)(s->flags | TPP_LINK_SF_SCHEMA_OK);
    } else {
        (void)tpp_link_ev_raise(l, TPP_LINK_EV_SCHEMAS_DIFFER, 0);
    }
    if (tpp_link_codec_pick(l, t.codecs, t.codecs_len) != TPP_LINK_OK) {
        (void)tpp_link_ev_raise(l, TPP_LINK_EV_NO_CODEC, 0); /* one event, no argument */
    }
    s->flags = (uint8_t)(s->flags | TPP_LINK_SF_SETUP_RCVD);
    tpp_link_setup_check_open(l);
    return TPP_LINK_OK;
}
