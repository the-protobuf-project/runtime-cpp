/**
 * @file noise_msg.c
 * The four messages of Noise_NNpsk0_25519_ChaChaPoly_SHA256 (Noise section 7: "-> psk, e" then "<- e, ee"), built from the symmetric state of noise.c. Built only
 * with TPP_LINK_SECURITY.
 */
#include "tpp/link/core/options.h"
#include "tpp/link/security/noise_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/mem.h"

/* MixKey(DH(e, re)): the library may reject re, and 32 zero bytes are rejected here (spec.md section 10.3); both are E_AUTH. */
static int32_t mix_dh(tpp_link_noise *n, const tpp_link_crypto *c) {
    static const uint8_t zero[32] = {0};
    uint8_t dh[32];
    int32_t rc = c->dh(c->user, n->e, n->re, dh);
    int32_t eq;
    if (rc != TPP_LINK_CRYPTO_OK) {
        c->wipe(c->user, dh, 32u);
        return rc == TPP_LINK_CRYPTO_E_REJECTED ? TPP_LINK_NOISE_E_AUTH : TPP_LINK_NOISE_E_CRYPTO;
    }
    eq = c->equal(c->user, dh, zero, 32u);
    rc = eq < 0 ? TPP_LINK_NOISE_E_CRYPTO : (eq == 1 ? TPP_LINK_NOISE_E_AUTH : tpp_link_noise_mix_key(n, c, dh, 32u));
    c->wipe(c->user, dh, 32u);
    c->wipe(c->user, n->e, 32u);
    return rc;
}

/* The tokens e (write): a key pair, e.public to out, MixHash and MixKey of it. */
static int32_t put_e(tpp_link_noise *n, const tpp_link_crypto *c, uint8_t *out) {
    int32_t rc;
    if (c->keypair(c->user, n->e, out) != TPP_LINK_CRYPTO_OK) {
        return TPP_LINK_NOISE_E_CRYPTO;
    }
    rc = tpp_link_noise_mix_hash(n, c, out, 32u);
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_mix_key(n, c, out, 32u) : rc;
}

/* The token e (read): re from in, MixHash and MixKey of it. */
static int32_t get_e(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *in) {
    int32_t rc;
    memcpy(n->re, in, 32u);
    rc = tpp_link_noise_mix_hash(n, c, n->re, 32u);
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_mix_key(n, c, n->re, 32u) : rc;
}

int32_t tpp_link_noise_write1(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *payload, uint32_t payload_len, uint8_t *out, uint32_t cap,
                              uint32_t *out_len) {
    uint32_t used = 0u;
    int32_t rc;
    if (n == NULL || c == NULL || out == NULL || out_len == NULL || (payload == NULL && payload_len > 0u) || cap < 48u + payload_len) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = put_e(n, c, out);
    if (rc == TPP_LINK_NOISE_OK) {
        rc = tpp_link_noise_encrypt_hash(n, c, payload, payload_len, &out[32], &used);
    }
    *out_len = 32u + used;
    return rc;
}

int32_t tpp_link_noise_read1(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *in, uint32_t len, uint8_t *payload, uint32_t cap,
                             uint32_t *payload_len) {
    int32_t rc;
    if (n == NULL || c == NULL || in == NULL || payload_len == NULL || (payload == NULL && cap > 0u) || len < 48u) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = get_e(n, c, in);
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_decrypt_hash(n, c, &in[32], len - 32u, payload, cap, payload_len) : rc;
}

int32_t tpp_link_noise_write2(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *payload, uint32_t payload_len, uint8_t *out, uint32_t cap,
                              uint32_t *out_len) {
    uint32_t used = 0u;
    int32_t rc;
    if (n == NULL || c == NULL || out == NULL || out_len == NULL || (payload == NULL && payload_len > 0u) || cap < 48u + payload_len) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = put_e(n, c, out);
    rc = rc == TPP_LINK_NOISE_OK ? mix_dh(n, c) : rc;
    if (rc == TPP_LINK_NOISE_OK) {
        rc = tpp_link_noise_encrypt_hash(n, c, payload, payload_len, &out[32], &used);
    }
    *out_len = 32u + used;
    return rc;
}

int32_t tpp_link_noise_read2(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *in, uint32_t len, uint8_t *payload, uint32_t cap,
                             uint32_t *payload_len) {
    int32_t rc;
    if (n == NULL || c == NULL || in == NULL || payload_len == NULL || (payload == NULL && cap > 0u) || len < 48u) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = get_e(n, c, in);
    rc = rc == TPP_LINK_NOISE_OK ? mix_dh(n, c) : rc;
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_decrypt_hash(n, c, &in[32], len - 32u, payload, cap, payload_len) : rc;
}

#endif /* TPP_LINK_SECURITY */
