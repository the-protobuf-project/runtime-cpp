/**
 * @file hs_msg.c
 * The two SECURE messages (spec.md section 10.3): the prologue, the start of the initiator, and the checks and Noise steps that answer a SECURE message of the peer.
 * The status that comes back is the final ACK status. The refusals are raised here, so that every refusal is one call of tpp_link_sec_refuse, which also wipes the
 * state of a handshake that failed. Split writes the two cipher keys where they stay (the fields e and re of the Noise state), so no key is copied or held on a stack.
 */
#include "tpp/link/security/sec_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

TPP_LINK_STATIC_ASSERT(offsetof(tpp_link_sec, u.k.send) == offsetof(tpp_link_sec, u.hs.e) && offsetof(tpp_link_sec, u.k.recv) == offsetof(tpp_link_sec, u.hs.re),
                       "Split writes the cipher keys over e and re");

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

void tpp_link_sec_keys(tpp_link *l) {
    tpp_link_sec *s = &l->sec;
    s->crypto->wipe(s->crypto->user, s->u.hs.h, 32u); /* the handshake hash, the one field that Split leaves; the keys are in the place of e and re */
    s->send_ctr = 0u;
    s->flags = (uint16_t)(s->flags | TPP_LINK_SECF_KEYED);
}

/* Split into the keys of the link: the initiator sends with the first key of Split and the responder with the second. */
static int32_t split(tpp_link *l) {
    tpp_link_sec *s = &l->sec;
    const int init = (s->flags & TPP_LINK_SECF_INITIATOR) != 0u;
    return tpp_link_noise_split(&s->u.hs, s->crypto, init ? s->u.k.send : s->u.k.recv, init ? s->u.k.recv : s->u.k.send);
}

/* The start of both sides: the prologue, the Noise start and the pre-shared key. Out of line, so that the 36 bytes of the prologue are not in the frame of the callers. */
TPP_LINK_NOINLINE static int32_t begin(tpp_link *l, uint32_t key_id, const uint8_t key[32]) {
    uint8_t pro[36];
    int32_t rc;
    tpp_link_sec_prologue(l, key_id, pro);
    rc = tpp_link_noise_start(&l->sec.u.hs, l->sec.crypto, pro, 36u);
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_psk(&l->sec.u.hs, l->sec.crypto, key) : rc;
}

int32_t tpp_link_sec_start(tpp_link *l, const uint8_t key[32]) {
    tpp_link_sec *s = &l->sec;
    uint8_t msg[48];
    uint32_t n = 0u;
    int32_t rc = begin(l, s->key_id, key);
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_write1(&s->u.hs, s->crypto, NULL, 0u, msg, (uint32_t)sizeof msg, &n) : rc;
    return rc == TPP_LINK_NOISE_OK ? tpp_link_sec_queue(l, s->key_id, msg) : rc; /* a failure leaves the state to tpp_link_sec_refuse */
}

/* The responder's first steps on message 1 (spec.md section 10.3 step 2): the key of key_id (UNKNOWN_ID), the length (MALFORMED), then Noise start and the key. The key is wiped here. */
TPP_LINK_NOINLINE static uint32_t resp_begin(tpp_link *l, uint32_t id, uint32_t len) {
    uint8_t key[32];
    int32_t rc = TPP_LINK_NOISE_E_ARG;
    const int found = l->sec.key_for(l->sec.user, id, key) == TPP_LINK_OK;
    if (found && len == TPP_LINK_SEC_MSG) {
        rc = begin(l, id, key);
    }
    l->sec.crypto->wipe(l->sec.crypto->user, key, (uint32_t)sizeof key);
    return !found ? (uint32_t)TPP_LINK_AS_UNKNOWN_ID : (rc == TPP_LINK_NOISE_OK ? (uint32_t)TPP_LINK_AS_OK : tpp_link_sec_status(rc));
}

/* The responder, message 1: Noise read, then message 2 is built and the Split is done before the answer, so a bad point is AUTH and no message 2 exists; message 2 queued. */
static uint32_t answer1(tpp_link *l, const uint8_t *p) {
    tpp_link_sec *s = &l->sec;
    uint8_t out[48];
    uint8_t none[1];
    uint32_t n = 0u;
    int32_t rc = tpp_link_noise_read1(&s->u.hs, s->crypto, &p[2], 48u, none, 0u, &n);
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_write2(&s->u.hs, s->crypto, NULL, 0u, out, (uint32_t)sizeof out, &n) : rc;
    rc = rc == TPP_LINK_NOISE_OK ? split(l) : rc;
    if (rc != TPP_LINK_NOISE_OK) {
        return tpp_link_sec_status(rc);
    }
    tpp_link_sec_keys(l);
    return tpp_link_sec_queue(l, p[1], out) == TPP_LINK_OK ? (uint32_t)TPP_LINK_AS_OK : (uint32_t)TPP_LINK_AS_UNSUPPORTED; /* channel 0 has its own slot: not expected, and never on without message 2 */
}

/* The initiator, message 2: Noise read, Split. */
static uint32_t answer2(tpp_link *l, const uint8_t *p) {
    tpp_link_sec *s = &l->sec;
    uint8_t none[1];
    uint32_t n = 0u;
    int32_t rc = tpp_link_noise_read2(&s->u.hs, s->crypto, &p[2], 48u, none, 0u, &n);
    rc = rc == TPP_LINK_NOISE_OK ? split(l) : rc;
    if (rc != TPP_LINK_NOISE_OK) {
        return tpp_link_sec_status(rc);
    }
    tpp_link_sec_keys(l);
    return (uint32_t)TPP_LINK_AS_OK;
}

/* The checks of spec.md section 10.3 in their order, then the Noise step; the status of the first failure. */
static uint32_t check(tpp_link *l, const uint8_t *p, uint32_t len) {
    tpp_link_sec *s = &l->sec;
    uint32_t status;
    if (len < 2u) {
        return (uint32_t)TPP_LINK_AS_MALFORMED;
    }
    if (p[0] != (uint8_t)TPP_LINK_SEC_SUITE) { /* an unknown suite, and for the initiator any suite other than the one it sent */
        return (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    }
    if ((s->flags & TPP_LINK_SECF_INITIATOR) != 0u) {
        if (p[1] != s->key_id) { /* answered like an unknown key_id (spec.md section 10.3) */
            return (uint32_t)TPP_LINK_AS_UNKNOWN_ID;
        }
        return len != TPP_LINK_SEC_MSG ? (uint32_t)TPP_LINK_AS_MALFORMED : answer2(l, p);
    }
    status = resp_begin(l, p[1], len);
    return status != (uint32_t)TPP_LINK_AS_OK ? status : answer1(l, p);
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
