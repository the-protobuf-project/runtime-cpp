/**
 * @file noise_msg.c
 * The four messages of Noise_NNpsk0_25519_ChaChaPoly_SHA256 (Noise section 7: "-> psk, e" then "<- e, ee"), built from the symmetric state of noise.c. Built only
 * with TPP_LINK_SECURITY. After a failure the state is not to be used again: the caller wipes it (tpp_link_noise_wipe).
 */
#include "tpp/link/core/options.h"
#include "tpp/link/security/noise_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/mem.h"

/* MixKey(DH(e, re)): the result goes into k, whose old value is not used again; the library may reject re, and 32 zero bytes are rejected here (spec.md section 10.3), both E_AUTH. */
static int32_t mix_dh(tpp_link_noise *n, const tpp_link_crypto *c) {
    static const uint8_t zero[32] = {0};
    int32_t rc = c->dh(c->user, n->e, n->re, n->k);
    int32_t eq;
    if (rc != TPP_LINK_CRYPTO_OK) {
        return rc == TPP_LINK_CRYPTO_E_REJECTED ? TPP_LINK_NOISE_E_AUTH : TPP_LINK_NOISE_E_CRYPTO;
    }
    eq = c->equal(c->user, n->k, zero, 32u);
    rc = eq < 0 ? TPP_LINK_NOISE_E_CRYPTO : (eq == 1 ? TPP_LINK_NOISE_E_AUTH : tpp_link_noise_mix_key(n, c, n->k, 32u));
    c->wipe(c->user, n->e, 32u);
    return rc;
}

/* The tokens e, write and read: MixHash and MixKey of a public key. */
static int32_t mix_pub(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *pub) {
    int32_t rc = tpp_link_noise_mix_hash(n, c, pub, 32u);
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_mix_key(n, c, pub, 32u) : rc;
}

/* Message 1 or 2 as the writer: a key pair, e.public to out, the DH of the second message (dh), then EncryptAndHash(payload). */
static int32_t write_msg(tpp_link_noise *n, const tpp_link_crypto *c, int dh, const uint8_t *payload, uint32_t payload_len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    uint32_t used = 0u;
    int32_t rc;
    if (n == NULL || c == NULL || out == NULL || out_len == NULL || (payload == NULL && payload_len > 0u) || cap < 48u + payload_len) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = c->keypair(c->user, n->e, out) == TPP_LINK_CRYPTO_OK ? mix_pub(n, c, out) : TPP_LINK_NOISE_E_CRYPTO;
    rc = (rc == TPP_LINK_NOISE_OK && dh != 0) ? mix_dh(n, c) : rc;
    rc = rc == TPP_LINK_NOISE_OK ? tpp_link_noise_encrypt_hash(n, c, payload, payload_len, &out[32], &used) : rc;
    *out_len = 32u + used;
    return rc;
}

/* Message 1 or 2 as the reader: re from in, the DH of the second message (dh), then DecryptAndHash of the rest. */
static int32_t read_msg(tpp_link_noise *n, const tpp_link_crypto *c, int dh, const uint8_t *in, uint32_t len, uint8_t *payload, uint32_t cap, uint32_t *payload_len) {
    int32_t rc;
    if (n == NULL || c == NULL || in == NULL || payload_len == NULL || (payload == NULL && cap > 0u) || len < 48u) {
        return TPP_LINK_NOISE_E_ARG;
    }
    memcpy(n->re, in, 32u);
    rc = mix_pub(n, c, n->re);
    rc = (rc == TPP_LINK_NOISE_OK && dh != 0) ? mix_dh(n, c) : rc;
    return rc == TPP_LINK_NOISE_OK ? tpp_link_noise_decrypt_hash(n, c, &in[32], len - 32u, payload, cap, payload_len) : rc;
}

int32_t tpp_link_noise_write1(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *payload, uint32_t payload_len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    return write_msg(n, c, 0, payload, payload_len, out, cap, out_len);
}

int32_t tpp_link_noise_read1(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *in, uint32_t len, uint8_t *payload, uint32_t cap, uint32_t *payload_len) {
    return read_msg(n, c, 0, in, len, payload, cap, payload_len);
}

int32_t tpp_link_noise_write2(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *payload, uint32_t payload_len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    return write_msg(n, c, 1, payload, payload_len, out, cap, out_len);
}

int32_t tpp_link_noise_read2(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *in, uint32_t len, uint8_t *payload, uint32_t cap, uint32_t *payload_len) {
    return read_msg(n, c, 1, in, len, payload, cap, payload_len);
}

#endif /* TPP_LINK_SECURITY */
