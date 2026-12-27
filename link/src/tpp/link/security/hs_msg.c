/**
 * @file hs_msg.c
 * The two SECURE messages (spec.md section 10.3): the prologue, the start of the initiator, and the checks and Noise steps that answer a SECURE message of the peer.
 * The status that comes back is the final ACK status. The refusals are raised here, so that every refusal is one call of tpp_link_sec_refuse.
 */
#include "tpp/link/security/sec_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

void tpp_link_sec_prologue(const tpp_link *l, uint32_t key_id, uint8_t out[36]) {
    const int init = (l->sec.flags & TPP_LINK_SECF_INITIATOR) != 0u;
    uint8_t own[9];
    const uint8_t *first, *second;
    uint32_t n1, n2, i;
    tpp_link_hello_own(l, own);
    first = init ? own : l->sec.peer; /* the initiator's HELLO part and nonce first, then the responder's */
    second = init ? l->sec.peer : own;
    n1 = init ? l->session.my_nonce : l->session.peer_nonce;
    n2 = init ? l->session.peer_nonce : l->session.my_nonce;
    memcpy(out, "tpp.link", 8u);
    out[8] = (uint8_t)TPP_LINK_SEC_SUITE;
    out[9] = (uint8_t)key_id;
    for (i = 0u; i < 4u; i++) {
        out[10u + i] = (uint8_t)(n1 >> (8u * i));
        out[23u + i] = (uint8_t)(n2 >> (8u * i));
    }
    memcpy(&out[14], first, 9u);
    memcpy(&out[27], second, 9u);
}

uint32_t tpp_link_sec_status(int32_t noise_rc) {
    return noise_rc == TPP_LINK_NOISE_E_AUTH ? (uint32_t)TPP_LINK_AS_AUTH
                                             : (noise_rc == TPP_LINK_NOISE_E_ARG ? (uint32_t)TPP_LINK_AS_MALFORMED : (uint32_t)TPP_LINK_AS_UNSUPPORTED);
}

void tpp_link_sec_keys(tpp_link *l, uint8_t k1[32], uint8_t k2[32]) {
    tpp_link_sec *s = &l->sec;
    const tpp_link_crypto *c = s->crypto;
    const int init = (s->flags & TPP_LINK_SECF_INITIATOR) != 0u;
    c->wipe(c->user, &s->u, (uint32_t)sizeof s->u); /* the Noise state goes, hash included */
    memcpy(s->u.k.send, init ? k1 : k2, 32u); /* the initiator sends with the first key of Split, the responder with the second */
    memcpy(s->u.k.recv, init ? k2 : k1, 32u);
    c->wipe(c->user, k1, 32u);
    c->wipe(c->user, k2, 32u);
    s->send_ctr = 0u;
    s->flags = (uint16_t)((s->flags | TPP_LINK_SECF_KEYED) & (uint16_t)~TPP_LINK_SECF_HS);
}

int32_t tpp_link_sec_start(tpp_link *l, const uint8_t key[32]) {
    tpp_link_sec *s = &l->sec;
    uint8_t pro[36];
    uint8_t msg[48];
    uint32_t n = 0u;
    int32_t rc;
    tpp_link_sec_prologue(l, s->key_id, pro);
    rc = tpp_link_noise_start(&s->u.hs, s->crypto, pro, 36u);
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_psk(&s->u.hs, s->crypto, key) : rc;
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_write1(&s->u.hs, s->crypto, NULL, 0u, msg, (uint32_t)sizeof msg, &n) : rc;
    if (rc == TPP_LINK_NOISE_OK) {
        s->flags = (uint16_t)(s->flags | TPP_LINK_SECF_HS);
        rc = tpp_link_sec_queue(l, s->key_id, msg);
    }
    if (rc != TPP_LINK_OK) {
        s->crypto->wipe(s->crypto->user, &s->u, (uint32_t)sizeof s->u);
        s->flags = (uint16_t)(s->flags & (uint16_t)~TPP_LINK_SECF_HS);
    }
    return rc;
}

/* The responder, message 1 (spec.md section 10.3 step 2): Noise read, then message 2 is built before the answer, so a bad point is AUTH and no message 2 exists; Split; message 2 queued. */
static uint32_t answer1(tpp_link *l, const uint8_t *p, const uint8_t key[32]) {
    tpp_link_sec *s = &l->sec;
    uint8_t pro[36];
    uint8_t out[48];
    uint8_t k1[32];
    uint8_t k2[32];
    uint8_t none[1];
    uint32_t n = 0u;
    int32_t rc;
    tpp_link_sec_prologue(l, p[1], pro);
    rc = tpp_link_noise_start(&s->u.hs, s->crypto, pro, 36u);
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_psk(&s->u.hs, s->crypto, key) : rc;
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_read1(&s->u.hs, s->crypto, &p[2], 48u, none, 0u, &n) : rc;
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_write2(&s->u.hs, s->crypto, NULL, 0u, out, (uint32_t)sizeof out, &n) : rc;
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_split(&s->u.hs, s->crypto, k1, k2) : rc;
    if (rc != TPP_LINK_NOISE_OK) {
        s->crypto->wipe(s->crypto->user, &s->u, (uint32_t)sizeof s->u);
        return tpp_link_sec_status(rc);
    }
    tpp_link_sec_keys(l, k1, k2);
    if (tpp_link_sec_queue(l, p[1], out) != TPP_LINK_OK) { /* channel 0 has its own slot, so this is not expected; never go on without message 2 */
        s->crypto->wipe(s->crypto->user, &s->u, (uint32_t)sizeof s->u);
        s->flags = (uint16_t)(s->flags & (uint16_t)~TPP_LINK_SECF_KEYED);
        return (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    }
    return (uint32_t)TPP_LINK_AS_OK;
}

/* The initiator, message 2: Noise read, Split. */
static uint32_t answer2(tpp_link *l, const uint8_t *p) {
    tpp_link_sec *s = &l->sec;
    uint8_t k1[32];
    uint8_t k2[32];
    uint8_t none[1];
    uint32_t n = 0u;
    int32_t rc = tpp_link_noise_read2(&s->u.hs, s->crypto, &p[2], 48u, none, 0u, &n);
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_split(&s->u.hs, s->crypto, k1, k2) : rc;
    if (rc != TPP_LINK_NOISE_OK) {
        s->crypto->wipe(s->crypto->user, &s->u, (uint32_t)sizeof s->u);
        return tpp_link_sec_status(rc);
    }
    tpp_link_sec_keys(l, k1, k2);
    return (uint32_t)TPP_LINK_AS_OK;
}

/* The checks of spec.md section 10.3 in their order, then the Noise step; the status of the first failure. */
static uint32_t check(tpp_link *l, const uint8_t *p, uint32_t len) {
    tpp_link_sec *s = &l->sec;
    const int init = (s->flags & TPP_LINK_SECF_INITIATOR) != 0u;
    uint8_t key[32];
    uint32_t status;
    if (len < 2u) {
        return (uint32_t)TPP_LINK_AS_MALFORMED;
    }
    if (p[0] != (uint8_t)TPP_LINK_SEC_SUITE) { /* an unknown suite, and for the initiator any suite other than the one it sent */
        return (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    }
    if (init) {
        if (p[1] != s->key_id) { /* answered like an unknown key_id (spec.md section 10.3) */
            return (uint32_t)TPP_LINK_AS_UNKNOWN_ID;
        }
        return len != TPP_LINK_SEC_MSG ? (uint32_t)TPP_LINK_AS_MALFORMED : answer2(l, p);
    }
    if (s->key_for(s->user, p[1], key) != TPP_LINK_OK) {
        return (uint32_t)TPP_LINK_AS_UNKNOWN_ID;
    }
    status = len != TPP_LINK_SEC_MSG ? (uint32_t)TPP_LINK_AS_MALFORMED : answer1(l, p, key);
    s->crypto->wipe(s->crypto->user, key, (uint32_t)sizeof key);
    return status;
}

int32_t tpp_link_sec_deliver(tpp_link *l, const uint8_t *payload, uint32_t len, uint32_t *status) {
    tpp_link_sec *s = &l->sec;
    const int init = (s->flags & TPP_LINK_SECF_INITIATOR) != 0u;
    *status = (uint32_t)TPP_LINK_AS_OK;
    if ((s->flags & TPP_LINK_SECF_NO_START) != 0u) { /* a side that did not start answers with the status it reported */
        *status = s->start_status;
    } else if ((s->flags & (TPP_LINK_SECF_REFUSED | TPP_LINK_SECF_KEYED)) != 0u || (init && (s->flags & TPP_LINK_SECF_SENT1) == 0u)) {
        *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED; /* not the message expected: not processed, and no refusal */
    } else {
        *status = check(l, payload, len);
        if (*status != (uint32_t)TPP_LINK_AS_OK) {
            tpp_link_sec_refuse(l, *status);
        }
    }
    return TPP_LINK_OK;
}

#endif /* TPP_LINK_SECURITY */
