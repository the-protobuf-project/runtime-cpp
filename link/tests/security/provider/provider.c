// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/provider/provider.c
 * The host test provider of tpp_link_crypto over Mbed TLS 3.6 (provider.h). Test only;
 * every call goes straight to the library.
 * @ingroup link_tests */
#include "provider.h"

#include <stdio.h>
#include <string.h>

#include "mbedtls/chachapoly.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"

void Hacl_Curve25519_crypto_scalarmult(uint8_t *mypublic, uint8_t *secret,
                                       uint8_t *basepoint);

/* X25519 of a point: out = scalar * point; the library clamps the scalar. */
static void scalarmult(uint8_t out[32], const uint8_t scalar[32],
                       const uint8_t point[32]) {
    uint8_t s[32], p[32];
    memcpy(s, scalar, 32u);
    memcpy(p, point, 32u);
    Hacl_Curve25519_crypto_scalarmult(out, s, p);
    mbedtls_platform_zeroize(s, sizeof s);
}

/// The X25519 public key of priv (priv times the base point 9).
int32_t tpp_test_x25519_public(const uint8_t priv[32], uint8_t pub[32]) {
    uint8_t base[32] = {9};
    scalarmult(pub, priv, base);
    return TPP_LINK_CRYPTO_OK;
}

/** Crypto keypair: a private key from /dev/urandom and its X25519 public key. */
static int32_t p_keypair(void *user, uint8_t priv[32], uint8_t pub[32]) {
    FILE *f = fopen("/dev/urandom", "rb");
    size_t n = 0;
    (void)user;
    if (f != NULL) {
        n = fread(priv, 1u, 32u, f);
        (void)fclose(f);
    }
    return n == 32u ? tpp_test_x25519_public(priv, pub) : TPP_LINK_CRYPTO_E_FAIL;
}

/** Crypto DH: X25519 of priv and pub (Link itself refuses an all-zero result). */
static int32_t p_dh(void *user, const uint8_t priv[32], const uint8_t pub[32],
                    uint8_t out[32]) {
    (void)user;
    scalarmult(out, priv,
               pub); /* the all-zero result is not rejected here: Link checks it */
    return TPP_LINK_CRYPTO_OK;
}

/** Crypto hash: SHA-256 of a then b, with mbed TLS. */
static int32_t p_hash(void *user, const uint8_t *a, uint32_t a_len, const uint8_t *b,
                      uint32_t b_len, uint8_t out[32]) {
    mbedtls_sha256_context c;
    int rc;
    (void)user;
    mbedtls_sha256_init(&c);
    rc = mbedtls_sha256_starts(&c, 0);
    rc = rc == 0 && a_len > 0u ? mbedtls_sha256_update(&c, a, a_len) : rc;
    rc = rc == 0 && b_len > 0u ? mbedtls_sha256_update(&c, b, b_len) : rc;
    rc = rc == 0 ? mbedtls_sha256_finish(&c, out) : rc;
    mbedtls_sha256_free(&c);
    return rc == 0 ? TPP_LINK_CRYPTO_OK : TPP_LINK_CRYPTO_E_FAIL;
}

/** Crypto HMAC: HMAC-SHA-256 of a then b under key, with mbed TLS. */
static int32_t p_hmac(void *user, const uint8_t *key, uint32_t key_len, const uint8_t *a,
                      uint32_t a_len, const uint8_t *b, uint32_t b_len, uint8_t out[32]) {
    mbedtls_md_context_t c;
    int rc;
    (void)user;
    mbedtls_md_init(&c);
    rc = mbedtls_md_setup(&c, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1);
    rc = rc == 0 ? mbedtls_md_hmac_starts(&c, key, key_len) : rc;
    rc = rc == 0 && a_len > 0u ? mbedtls_md_hmac_update(&c, a, a_len) : rc;
    rc = rc == 0 && b_len > 0u ? mbedtls_md_hmac_update(&c, b, b_len) : rc;
    rc = rc == 0 ? mbedtls_md_hmac_finish(&c, out) : rc;
    mbedtls_md_free(&c);
    return rc == 0 ? TPP_LINK_CRYPTO_OK : TPP_LINK_CRYPTO_E_FAIL;
}

/** Crypto seal: ChaCha20-Poly1305 of in with ad; the 16-byte tag follows the ciphertext.
 */
static int32_t p_seal(void *user, const uint8_t key[32], const uint8_t nonce[12],
                      const uint8_t *ad, uint32_t ad_len, const uint8_t *in, uint32_t len,
                      uint8_t *out) {
    mbedtls_chachapoly_context c;
    uint8_t tag[16];
    int rc;
    (void)user;
    mbedtls_chachapoly_init(&c);
    rc = mbedtls_chachapoly_setkey(&c, key);
    rc = rc == 0 ? mbedtls_chachapoly_encrypt_and_tag(&c, len, nonce, ad, ad_len, in, out,
                                                      tag)
                 : rc;
    mbedtls_chachapoly_free(&c);
    if (rc == 0) {
        memcpy(&out[len], tag, 16u);
    }
    return rc == 0 ? TPP_LINK_CRYPTO_OK : TPP_LINK_CRYPTO_E_FAIL;
}

/** Crypto open: checks the tag and decrypts; Auth when the tag is wrong. */
static int32_t p_open(void *user, const uint8_t key[32], const uint8_t nonce[12],
                      const uint8_t *ad, uint32_t ad_len, const uint8_t *in, uint32_t len,
                      uint8_t *out) {
    mbedtls_chachapoly_context c;
    uint8_t tag[16];
    int rc;
    (void)user;
    memcpy(tag, &in[len], 16u); /* in and out may be one buffer: the tag is read before
                                   the output is written */
    mbedtls_chachapoly_init(&c);
    rc = mbedtls_chachapoly_setkey(&c, key);
    rc = rc == 0
             ? mbedtls_chachapoly_auth_decrypt(&c, len, nonce, ad, ad_len, tag, in, out)
             : rc;
    mbedtls_chachapoly_free(&c);
    if (rc == 0) {
        return TPP_LINK_CRYPTO_OK;
    }
    return rc == MBEDTLS_ERR_CHACHAPOLY_AUTH_FAILED ? TPP_LINK_CRYPTO_E_AUTH
                                                    : TPP_LINK_CRYPTO_E_FAIL;
}

/* The library's constant-time compare is not exported by this configuration: the usual
 * accumulate-the-differences loop (test provider only; a device uses its library's). */
static int32_t p_equal(void *user, const uint8_t *a, const uint8_t *b, uint32_t len) {
    volatile uint8_t diff = 0u;
    uint32_t i;
    (void)user;
    for (i = 0u; i < len; i++) {
        diff = (uint8_t)(diff | (uint8_t)(a[i] ^ b[i]));
    }
    return diff == 0u ? 1 : 0;
}

/** Crypto wipe: zeroes p in a way the compiler cannot drop. */
static void p_wipe(void *user, void *p, uint32_t len) {
    (void)user;
    mbedtls_platform_zeroize(p, len);
}

/// The crypto interface of the test provider: the functions of this file over
/// /dev/urandom.
const tpp_link_crypto *tpp_test_crypto(void) {
    static const tpp_link_crypto c = {
        sizeof(tpp_link_crypto),
        TPP_LINK_SECURITY_ABI_VERSION,
        NULL,
        p_keypair,
        p_dh,
        p_hash,
        p_hmac,
        p_seal,
        p_open,
        p_equal,
        p_wipe,
    };
    return &c;
}
