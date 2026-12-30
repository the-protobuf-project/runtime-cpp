// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/sec_enable.c
 * The calls of the application (spec.md section 10.2 and 10.4: tpp_link_security_enable
 * and the counters), the wiping of the state, and the small notes of the receive pipeline
 * that the handshake needs. Every file of the security library is empty unless
 * TPP_LINK_SECURITY is 1.
 * @ingroup link_security */
#include "tpp/link/security/sec.h"

#include "tpp/link/core/mem.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"

int32_t tpp_link_security_enable(tpp_link *l, const tpp_link_security *cfg) {
    const tpp_link_crypto *c;
    if (l == NULL || cfg == NULL || cfg->crypto == NULL || cfg->key_for == NULL ||
        cfg->scratch == NULL || cfg->key_id > 255u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    c = cfg->crypto;
    if (cfg->struct_size < TPP_LINK_SIZE(tpp_link_security) ||
        (cfg->abi_version >> 16) != (TPP_LINK_SECURITY_ABI_VERSION >> 16) ||
        c->struct_size < TPP_LINK_SIZE(tpp_link_crypto) ||
        (c->abi_version >> 16) != (TPP_LINK_SECURITY_ABI_VERSION >> 16)) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    if (c->keypair == NULL || c->dh == NULL || c->hash == NULL || c->hmac == NULL ||
        c->seal == NULL || c->open == NULL || c->equal == NULL || c->wipe == NULL ||
        (l->kept.max_packet > TPP_LINK_SEAL_BYTES &&
         cfg->scratch_len < (uint32_t)l->kept.max_packet - TPP_LINK_SEAL_BYTES)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (l->session.state != TPP_LINK_STATE_CLOSED || tpp_link_sec_required(l) ||
        (l->session.flags & TPP_LINK_SF_IN_CALLBACK) != 0u) {
        return TPP_LINK_E_BAD_STATE;
    }
    l->sec.crypto = c;
    l->sec.key_for = cfg->key_for;
    l->sec.user = cfg->user;
    l->sec.scratch = cfg->scratch;
    l->sec.key_id = (uint8_t)cfg->key_id;
    l->sec.flags = (uint16_t)TPP_LINK_SECF_REQUIRED;
    return TPP_LINK_OK;
}

int32_t tpp_link_get_security_counters(const tpp_link *l,
                                       tpp_link_security_counters *out) {
#if TPP_LINK_COUNTERS
    if (l == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (out->struct_size < TPP_LINK_SIZE(tpp_link_security_counters) ||
        (out->abi_version >> 16) != (TPP_LINK_SECURITY_ABI_VERSION >> 16)) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    out->plain = l->counters[TPP_LINK_C_PLAIN];
    out->no_keys = l->counters[TPP_LINK_C_NO_KEYS];
    out->replay = l->counters[TPP_LINK_C_REPLAY];
    out->auth = l->counters[TPP_LINK_C_AUTH];
    out->reserved = 0u;
    out->reserved2 = 0u;
    return TPP_LINK_OK;
#else
    (void)l;
    (void)out;
    return TPP_LINK_E_UNSUPPORTED;
#endif
}

void tpp_link_sec_clear(tpp_link *l, int keep_send) {
    tpp_link_sec *s = &l->sec;
    const int keep = keep_send != 0 && (s->flags & TPP_LINK_SECF_KEYED) != 0u;
    if (s->crypto != NULL) {
        if (keep) {
            s->crypto->wipe(s->crypto->user, s->u.k.recv,
                            (uint32_t)sizeof s->u.k
                                .recv); /* the CLOSE of a local close is still sealed */
        } else {
            s->crypto->wipe(s->crypto->user, &s->u, (uint32_t)sizeof s->u);
        }
    }
    s->flags =
        (uint16_t)(s->flags & (keep ? (TPP_LINK_SECF_REQUIRED | TPP_LINK_SECF_KEYED)
                                    : TPP_LINK_SECF_REQUIRED));
    s->flags = (uint16_t)(s->flags | (keep ? TPP_LINK_SECF_KEEP : 0u));
    s->send_ctr = keep ? s->send_ctr : 0u;
    s->replay_hi = 0u;
    s->replay_map[0] = 0u;
    s->replay_map[1] = 0u;
    s->start_status = 0u;
    memset(s->peer, 0, sizeof s->peer);
}

void tpp_link_sec_peer(tpp_link *l, const tpp_link_pkt *h) {
    uint8_t *p = l->sec.peer;
    p[0] = h->versions;
    p[1] = (uint8_t)(h->max_packet & 0xFFu);
    p[2] = (uint8_t)(h->max_packet >> 8);
    p[3] = (uint8_t)(h->max_message & 0xFFu);
    p[4] = (uint8_t)(h->max_message >> 8);
    p[5] = h->frag_window;
    p[6] = h->capabilities;
    p[7] = (uint8_t)(h->names_count & 0xFFu);
    p[8] = (uint8_t)(h->names_count >> 8);
}

void tpp_link_sec_rx_plain(tpp_link *l, int plain) {
    l->sec.flags =
        (uint16_t)(plain != 0 ? (l->sec.flags | TPP_LINK_SECF_RX_PLAIN)
                              : (l->sec.flags & (uint16_t)~TPP_LINK_SECF_RX_PLAIN));
}

void tpp_link_sec_finished(tpp_link *l, uint32_t kind) {
    const int note = kind == (uint32_t)TPP_LINK_OP_SECURE &&
                     (l->sec.flags & TPP_LINK_SECF_RX_PLAIN) != 0u;
    l->sec.flags = (uint16_t)(note ? (l->sec.flags | TPP_LINK_SECF_NOTE)
                                   : (l->sec.flags & (uint16_t)~TPP_LINK_SECF_NOTE));
}

#endif /* TPP_LINK_SECURITY */
