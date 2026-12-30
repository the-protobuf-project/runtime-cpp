// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/src/psa.c
 * The crypto interface of Link's own protection (tpp/link/security.h) over the PSA Crypto
 * API: X25519, ChaCha20-Poly1305, SHA-256 and HMAC-SHA-256 all come from the library, and
 * nothing here is cryptography of ours. The same file serves the ESP32-S3 (the Mbed TLS 4
 * of ESP-IDF 6.1) and a computer (the same sources, built by CMakeLists.txt); only the
 * source of the private keys differs (random.h). Empty unless the build has
 * TPP_LINK_SECURITY=1.
 *
 * Memory: this file has no state and takes no heap, but PSA does. Each hmac, seal, open,
 * dh and keypair imports its key, for which PSA takes a block of the key's size, and dh
 * and keypair take the numbers of the curve. All of it is wiped and given back before the
 * function returns, also after an error. hash takes none. When the heap is empty the
 * function returns E_FAIL: a handshake then fails and a session ends (Lost::Security).
 * Nothing is ever sent plain instead.
 * @ingroup fw_crypto */
#include "tpp/firmware/crypto/crypto.h"

#if defined(TPP_LINK_SECURITY) && TPP_LINK_SECURITY

#include <string.h>

#include "mbedtls/constant_time.h"
#include "mbedtls/platform_util.h"
#include "psa/crypto.h"
#include "random.h"

#if !defined(PSA_WANT_ALG_CHACHA20_POLY1305) || !defined(PSA_WANT_KEY_TYPE_CHACHA20) || \
    !defined(PSA_WANT_ECC_MONTGOMERY_255) || !defined(PSA_WANT_ALG_ECDH) ||             \
    !defined(PSA_WANT_ALG_HMAC) || !defined(PSA_WANT_ALG_SHA_256)
#error \
    "Link's protection needs X25519, ChaCha20-Poly1305 and HMAC-SHA-256 of Mbed TLS: on ESP-IDF set CONFIG_TPP_FW_ENCRYPTION=y, which selects them"
#endif

/** The private and the public half of X25519, as PSA names them. */
#define X25519_PAIR PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_MONTGOMERY)

/** What Link is told for a result of PSA. @param st the result of PSA @return
 * TPP_LINK_CRYPTO_OK on PSA_SUCCESS, else TPP_LINK_CRYPTO_E_FAIL */
static int32_t said(psa_status_t st) {
    return st == PSA_SUCCESS ? TPP_LINK_CRYPTO_OK : TPP_LINK_CRYPTO_E_FAIL;
}

/** Gives PSA a key for one use. @param type the type of the key @param usage what the key
 * may do @param alg the one algorithm of the key @param key the bytes of the key
 * @param len how many bytes key has @param id where the id of the key is put @return the
 * result of psa_import_key */
static psa_status_t take(psa_key_type_t type, psa_key_usage_t usage, psa_algorithm_t alg,
                         const uint8_t *key, size_t len, mbedtls_svc_key_id_t *id) {
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, type);
    psa_set_key_usage_flags(&a, usage);
    psa_set_key_algorithm(&a, alg);
    return psa_import_key(&a, key, len, id);
}

/** tpp_link_crypto.keypair: the private key from the chip's or the computer's generator,
 * or E_FAIL when nothing feeds it. @param user not used
 * @param priv where the private key is put; wiped on an error @param pub where the public
 * key is put @return TPP_LINK_CRYPTO_OK or TPP_LINK_CRYPTO_E_FAIL */
static int32_t p_keypair(void *user, uint8_t priv[32], uint8_t pub[32]) {
    mbedtls_svc_key_id_t id = MBEDTLS_SVC_KEY_ID_INIT;
    size_t n = 0;
    psa_status_t st = PSA_ERROR_INSUFFICIENT_ENTROPY;
    (void)user;
    if (tpp_fw_random(priv, 32u) == 0) {
        st = take(X25519_PAIR, PSA_KEY_USAGE_DERIVE, PSA_ALG_ECDH, priv, 32u, &id);
    }
    if (st == PSA_SUCCESS) {
        st = psa_export_public_key(id, pub, 32u, &n);
        (void)psa_destroy_key(id);
    }
    if (st == PSA_SUCCESS && n == 32u) {
        return TPP_LINK_CRYPTO_OK;
    }
    mbedtls_platform_zeroize(priv, 32u);
    return TPP_LINK_CRYPTO_E_FAIL;
}

/** tpp_link_crypto.dh. PSA refuses a public value of low order by itself: E_REJECTED.
 * @param user not used @param priv our private key @param pub the other side's public key
 * @param out where the shared secret is put @return TPP_LINK_CRYPTO_OK,
 * TPP_LINK_CRYPTO_E_REJECTED or TPP_LINK_CRYPTO_E_FAIL */
static int32_t p_dh(void *user, const uint8_t priv[32], const uint8_t pub[32],
                    uint8_t out[32]) {
    mbedtls_svc_key_id_t id = MBEDTLS_SVC_KEY_ID_INIT;
    size_t n = 0;
    psa_status_t st =
        take(X25519_PAIR, PSA_KEY_USAGE_DERIVE, PSA_ALG_ECDH, priv, 32u, &id);
    (void)user;
    if (st != PSA_SUCCESS) {
        return TPP_LINK_CRYPTO_E_FAIL;
    }
    st = psa_raw_key_agreement(PSA_ALG_ECDH, id, pub, 32u, out, 32u, &n);
    (void)psa_destroy_key(id);
    if (st == PSA_ERROR_INVALID_ARGUMENT) {
        return TPP_LINK_CRYPTO_E_REJECTED;
    }
    return st == PSA_SUCCESS && n == 32u ? TPP_LINK_CRYPTO_OK : TPP_LINK_CRYPTO_E_FAIL;
}

/** tpp_link_crypto.hash. PSA reads both parts before it writes out, so out may be one of
 * them. @param user not used @param a the first part
 * @param a_len how many bytes a has @param b the second part @param b_len how many bytes
 * b has @param out where the SHA-256 of a and then b is put @return TPP_LINK_CRYPTO_OK or
 * TPP_LINK_CRYPTO_E_FAIL */
static int32_t p_hash(void *user, const uint8_t *a, uint32_t a_len, const uint8_t *b,
                      uint32_t b_len, uint8_t out[32]) {
    psa_hash_operation_t op = PSA_HASH_OPERATION_INIT;
    size_t n = 0;
    psa_status_t st = psa_hash_setup(&op, PSA_ALG_SHA_256);
    (void)user;
    if (st == PSA_SUCCESS && a_len > 0u) {
        st = psa_hash_update(&op, a, a_len);
    }
    if (st == PSA_SUCCESS && b_len > 0u) {
        st = psa_hash_update(&op, b, b_len);
    }
    if (st == PSA_SUCCESS) {
        st = psa_hash_finish(&op, out, 32u, &n);
    }
    (void)psa_hash_abort(&op);
    return said(st);
}

/** tpp_link_crypto.hmac. PSA has no empty key; HMAC fills a key up with zeros (RFC 2104),
 * so the empty key and one zero byte are the same key.
 * @param user not used @param key the key @param key_len how many bytes key has @param a
 * the first part @param a_len how many bytes a has @param b the second part
 * @param b_len how many bytes b has @param out where the HMAC-SHA-256 of a and then b is
 * put @return TPP_LINK_CRYPTO_OK or TPP_LINK_CRYPTO_E_FAIL */
static int32_t p_hmac(void *user, const uint8_t *key, uint32_t key_len, const uint8_t *a,
                      uint32_t a_len, const uint8_t *b, uint32_t b_len, uint8_t out[32]) {
    static const uint8_t zero = 0u;
    mbedtls_svc_key_id_t id = MBEDTLS_SVC_KEY_ID_INIT;
    psa_mac_operation_t op = PSA_MAC_OPERATION_INIT;
    size_t n = 0;
    psa_status_t st =
        take(PSA_KEY_TYPE_HMAC, PSA_KEY_USAGE_SIGN_MESSAGE, PSA_ALG_HMAC(PSA_ALG_SHA_256),
             key_len > 0u ? key : &zero, key_len > 0u ? key_len : 1u, &id);
    (void)user;
    if (st != PSA_SUCCESS) {
        return TPP_LINK_CRYPTO_E_FAIL;
    }
    st = psa_mac_sign_setup(&op, id, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    if (st == PSA_SUCCESS && a_len > 0u) {
        st = psa_mac_update(&op, a, a_len);
    }
    if (st == PSA_SUCCESS && b_len > 0u) {
        st = psa_mac_update(&op, b, b_len);
    }
    if (st == PSA_SUCCESS) {
        st = psa_mac_sign_finish(&op, out, 32u, &n);
    }
    (void)psa_mac_abort(&op);
    (void)psa_destroy_key(id);
    return said(st);
}

/** tpp_link_crypto.seal: PSA writes the ciphertext and then the tag, which is Link's
 * layout. @param user not used @param key the key @param nonce the nonce
 * @param ad the associated data @param ad_len how many bytes ad has @param in the
 * plaintext @param len how many bytes in has @param out where len + 16 bytes go
 * @return TPP_LINK_CRYPTO_OK or TPP_LINK_CRYPTO_E_FAIL */
static int32_t p_seal(void *user, const uint8_t key[32], const uint8_t nonce[12],
                      const uint8_t *ad, uint32_t ad_len, const uint8_t *in, uint32_t len,
                      uint8_t *out) {
    mbedtls_svc_key_id_t id = MBEDTLS_SVC_KEY_ID_INIT;
    size_t n = 0;
    psa_status_t st = take(PSA_KEY_TYPE_CHACHA20, PSA_KEY_USAGE_ENCRYPT,
                           PSA_ALG_CHACHA20_POLY1305, key, 32u, &id);
    (void)user;
    if (st == PSA_SUCCESS) {
        st = psa_aead_encrypt(id, PSA_ALG_CHACHA20_POLY1305, nonce, 12u, ad, ad_len, in,
                              len, out, (size_t)len + 16u, &n);
        (void)psa_destroy_key(id);
    }
    return st == PSA_SUCCESS && n == (size_t)len + 16u ? TPP_LINK_CRYPTO_OK
                                                       : TPP_LINK_CRYPTO_E_FAIL;
}

/** tpp_link_crypto.open. @param user not used @param key the key @param nonce the nonce
 * @param ad the associated data @param ad_len how many bytes ad has
 * @param in the ciphertext and then its 16-byte tag @param len how many bytes of
 * plaintext in holds @param out where the len bytes of plaintext go
 * @return TPP_LINK_CRYPTO_OK, TPP_LINK_CRYPTO_E_AUTH when the tag is wrong, or
 * TPP_LINK_CRYPTO_E_FAIL */
static int32_t p_open(void *user, const uint8_t key[32], const uint8_t nonce[12],
                      const uint8_t *ad, uint32_t ad_len, const uint8_t *in, uint32_t len,
                      uint8_t *out) {
    mbedtls_svc_key_id_t id = MBEDTLS_SVC_KEY_ID_INIT;
    size_t n = 0;
    psa_status_t st = take(PSA_KEY_TYPE_CHACHA20, PSA_KEY_USAGE_DECRYPT,
                           PSA_ALG_CHACHA20_POLY1305, key, 32u, &id);
    (void)user;
    if (st != PSA_SUCCESS) {
        return TPP_LINK_CRYPTO_E_FAIL;
    }
    st = psa_aead_decrypt(id, PSA_ALG_CHACHA20_POLY1305, nonce, 12u, ad, ad_len, in,
                          (size_t)len + 16u, out, len, &n);
    (void)psa_destroy_key(id);
    if (st == PSA_ERROR_INVALID_SIGNATURE) {
        return TPP_LINK_CRYPTO_E_AUTH;
    }
    return st == PSA_SUCCESS && n == len ? TPP_LINK_CRYPTO_OK : TPP_LINK_CRYPTO_E_FAIL;
}

/** tpp_link_crypto.equal: the library's constant-time comparison. @param user not used
 * @param a the one side @param b the other side
 * @param len how many bytes are compared @return 1 when they are the same, else 0 */
static int32_t p_equal(void *user, const uint8_t *a, const uint8_t *b, uint32_t len) {
    (void)user;
    return mbedtls_ct_memcmp(a, b, len) == 0 ? 1 : 0;
}

/** tpp_link_crypto.wipe. @param user not used @param p what is wiped @param len how many
 * bytes */
static void p_wipe(void *user, void *p, uint32_t len) {
    (void)user;
    mbedtls_platform_zeroize(p, len);
}

const tpp_link_crypto *tpp_fw_crypto(void) {
    static const tpp_link_crypto crypto = {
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
    return psa_crypto_init() == PSA_SUCCESS ? &crypto : NULL;
}

#else
/** An empty file is not C. */
typedef int tpp_fw_crypto_not_built;
#endif
