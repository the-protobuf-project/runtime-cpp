/**
 * @file noise.c
 * The Noise symmetric state (Noise sections 5.1 to 5.3: MixHash, MixKey, MixKeyAndHash, EncryptAndHash, DecryptAndHash, Split) and the HKDF of Noise section 4.3,
 * all through the crypto interface. Built only with TPP_LINK_SECURITY.
 */
#include "tpp/link/core/options.h"
#include "tpp/link/security/noise_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/mem.h"

/* The zero nonce of the handshake (counter 0). */
static void nonce0(uint8_t nonce[12]) {
    tpp_link_noise_nonce(0u, nonce);
}

/* h = HASH(h || data). */
int32_t tpp_link_noise_mix_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *data, uint32_t len) {
    return c->hash(c->user, n->h, 32u, data, len, n->h) == TPP_LINK_CRYPTO_OK ? TPP_LINK_NOISE_OK : TPP_LINK_NOISE_E_CRYPTO;
}

/* Noise HKDF (section 4.3) of ck and ikm into o1, o2 and, when o3 is not NULL, o3. */
static int32_t hkdf(const tpp_link_crypto *c, const uint8_t ck[32], const uint8_t *ikm, uint32_t len, uint8_t o1[32], uint8_t o2[32], uint8_t o3[32]) {
    static const uint8_t one = 1u, two = 2u, three = 3u;
    uint8_t t[32];
    int32_t rc = TPP_LINK_NOISE_E_CRYPTO;
    if (c->hmac(c->user, ck, 32u, ikm, len, NULL, 0u, t) == TPP_LINK_CRYPTO_OK &&
        c->hmac(c->user, t, 32u, &one, 1u, NULL, 0u, o1) == TPP_LINK_CRYPTO_OK &&
        c->hmac(c->user, t, 32u, o1, 32u, &two, 1u, o2) == TPP_LINK_CRYPTO_OK &&
        (o3 == NULL || c->hmac(c->user, t, 32u, o2, 32u, &three, 1u, o3) == TPP_LINK_CRYPTO_OK)) {
        rc = TPP_LINK_NOISE_OK;
    }
    c->wipe(c->user, t, 32u);
    return rc;
}

/* MixKey(ikm): ck, k = HKDF(ck, ikm, 2); the cipher nonce is reset to 0. */
int32_t tpp_link_noise_mix_key(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *ikm, uint32_t len) {
    uint8_t o1[32], o2[32];
    int32_t rc = hkdf(c, n->ck, ikm, len, o1, o2, NULL);
    if (rc == TPP_LINK_NOISE_OK) {
        memcpy(n->ck, o1, 32u);
        memcpy(n->k, o2, 32u);
        n->has_k = 1u;
    }
    c->wipe(c->user, o1, 32u);
    c->wipe(c->user, o2, 32u);
    return rc;
}

int32_t tpp_link_noise_start(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *prologue, uint32_t len) {
    if (n == NULL || c == NULL || (prologue == NULL && len > 0u)) {
        return TPP_LINK_NOISE_E_ARG;
    }
    memset(n, 0, sizeof *n);
    if (c->hash(c->user, (const uint8_t *)TPP_LINK_NOISE_NAME, TPP_LINK_NOISE_NAME_LEN, NULL, 0u, n->h) != TPP_LINK_CRYPTO_OK) {
        return TPP_LINK_NOISE_E_CRYPTO;
    }
    memcpy(n->ck, n->h, 32u);
    return tpp_link_noise_mix_hash(n, c, prologue, len);
}

int32_t tpp_link_noise_psk(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t psk[32]) {
    uint8_t o1[32], o2[32], o3[32];
    int32_t rc = hkdf(c, n->ck, psk, 32u, o1, o2, o3); /* MixKeyAndHash: ck, temp_h, temp_k = HKDF(ck, ikm, 3) */
    if (rc == TPP_LINK_NOISE_OK) {
        memcpy(n->ck, o1, 32u);
        rc = tpp_link_noise_mix_hash(n, c, o2, 32u);
        memcpy(n->k, o3, 32u);
        n->has_k = 1u;
    }
    c->wipe(c->user, o1, 32u);
    c->wipe(c->user, o2, 32u);
    c->wipe(c->user, o3, 32u);
    return rc;
}

/* EncryptAndHash(pt): out gets len + 16 bytes (len bytes when there is no key); returns the length written in *out_len. The nonce is 0. */
int32_t tpp_link_noise_encrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *pt, uint32_t len, uint8_t *out, uint32_t *out_len) {
    uint8_t nonce[12];
    if (n->has_k == 0u) {
        if (pt != out) {
            memmove(out, pt, len);
        }
        *out_len = len;
    } else {
        nonce0(nonce);
        if (c->seal(c->user, n->k, nonce, n->h, 32u, pt, len, out) != TPP_LINK_CRYPTO_OK) {
            return TPP_LINK_NOISE_E_CRYPTO;
        }
        *out_len = len + 16u;
    }
    return tpp_link_noise_mix_hash(n, c, out, *out_len);
}

/* DecryptAndHash(ct of len bytes): plaintext into out; *out_len is its length. A tag that fails is E_AUTH. */
int32_t tpp_link_noise_decrypt_hash(tpp_link_noise *n, const tpp_link_crypto *c, const uint8_t *ct, uint32_t len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    uint8_t nonce[12];
    uint32_t pt = n->has_k != 0u ? len - 16u : len;
    int32_t rc;
    if ((n->has_k != 0u && len < 16u) || pt > cap) {
        return n->has_k != 0u && len < 16u ? TPP_LINK_NOISE_E_AUTH : TPP_LINK_NOISE_E_ARG;
    }
    if (n->has_k == 0u) {
        memmove(out, ct, len);
    } else {
        nonce0(nonce);
        rc = c->open(c->user, n->k, nonce, n->h, 32u, ct, pt, out);
        if (rc != TPP_LINK_CRYPTO_OK) {
            return rc == TPP_LINK_CRYPTO_E_AUTH ? TPP_LINK_NOISE_E_AUTH : TPP_LINK_NOISE_E_CRYPTO;
        }
    }
    *out_len = pt;
    return tpp_link_noise_mix_hash(n, c, ct, len);
}

int32_t tpp_link_noise_split(tpp_link_noise *n, const tpp_link_crypto *c, uint8_t k1[32], uint8_t k2[32]) {
    int32_t rc;
    if (n == NULL || c == NULL || k1 == NULL || k2 == NULL) {
        return TPP_LINK_NOISE_E_ARG;
    }
    rc = hkdf(c, n->ck, NULL, 0u, k1, k2, NULL);
    c->wipe(c->user, n->ck, 32u);
    c->wipe(c->user, n->k, 32u);
    c->wipe(c->user, n->e, 32u);
    c->wipe(c->user, n->re, 32u);
    n->has_k = 0u;
    return rc;
}

void tpp_link_noise_wipe(tpp_link_noise *n, const tpp_link_crypto *c) {
    c->wipe(c->user, n, (uint32_t)sizeof *n);
}

void tpp_link_noise_nonce(uint64_t counter, uint8_t nonce[12]) {
    uint32_t i;
    for (i = 0u; i < 4u; i++) {
        nonce[i] = 0u;
    }
    for (i = 0u; i < 8u; i++) {
        nonce[4u + i] = (uint8_t)(counter >> (8u * i));
    }
}

#endif /* TPP_LINK_SECURITY */
