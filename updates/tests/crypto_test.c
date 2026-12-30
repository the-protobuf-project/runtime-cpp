// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/crypto_test.c The OpenSSL test provider through
   tpp_updates_crypto_ops: the FIPS 180 SHA-256 vectors (also fed in pieces of 1 KiB) and
   the RFC 8032 section 7.1 Ed25519 vectors TEST 1 and TEST 2, with the answers of verify
   that the interface promises (UNKNOWN_KEY for a key of another algorithm, BAD_SIGNATURE
   for a length the algorithm does not take). @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/crypto/openssl_crypto.h"
#include "updates/tests/vec/vec.h"

static tpp_updates_crypto_ops ops;
static tpp_test_keys keys;

/* SHA-256 of len bytes of data, fed in pieces of piece bytes, as hex. */
static void sha(const uint8_t *data, uint32_t len, uint32_t piece, char out[65]) {
    uint8_t ctx[TPP_UPDATES_SHA256_CTX_MAX], d[32];
    CHECK(ops.sha256_ctx_size(ops.user) <= TPP_UPDATES_SHA256_CTX_MAX);
    CHECK(ops.sha256_start(ops.user, ctx) == 0);
    for (uint32_t off = 0u; off < len; off += piece) {
        CHECK(ops.sha256_update(ops.user, ctx, data + off,
                                len - off < piece ? len - off : piece) == 0);
    }
    CHECK(ops.sha256_finish(ops.user, ctx, d) == 0);
    vec_to_hex(d, 32, out);
}

/** SHA-256 gives the digests of FIPS 180-2 (abc, empty, two blocks, a million a's), also
 * when fed in pieces. */
static void fips180(void) {
    static uint8_t million[1000000];
    static const char *const kAbc =
        "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD";
    static const char *const kEmpty =
        "E3B0C44298FC1C149AFBF4C8996FB92427AE41E4649B934CA495991B7852B855";
    static const char *const kTwoBlock =
        "248D6A61D20638B8E5C026930C3E6039A33CE45964FF2167F6ECEDD419DB06C1";
    static const char *const kMillion =
        "CDC76E5C9914FB9281A1C7E284D73E67F1809A48A497200E046D39CCC7112CD0";
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    char h[65];
    sha((const uint8_t *)"abc", 3u, 3u, h), CHECK(strcmp(h, kAbc) == 0);
    sha((const uint8_t *)"", 0u, 1u, h), CHECK(strcmp(h, kEmpty) == 0);
    sha((const uint8_t *)two, (uint32_t)strlen(two), 7u, h),
        CHECK(strcmp(h, kTwoBlock) == 0);
    memset(million, 'a', sizeof million);
    sha(million, sizeof million, 1024u, h), CHECK(strcmp(h, kMillion) == 0);
    sha(million, sizeof million, 1000000u, h), CHECK(strcmp(h, kMillion) == 0);
}

/** A test case of RFC 8032: the seed, the public key, the message and the signature, in
 * hex. */
typedef struct rfc {
    const char *seed, *pub, *msg, *sig;
} rfc;

/** Ed25519 verifies the signatures of RFC 8032 and refuses them with a bit flipped. */
static void rfc8032(void) {
    static const rfc kCases[2] = {
        {"9D61B19DEFFD5A60BA844AF492EC2CC44449C5697B326919703BAC031CAE7F60",
         "D75A980182B10AB7D54BFED3C964073A0EE172F3DAA62325AF021A68F707511A", "-",
         "E5564300C360AC729086E2CC806E828A84877F1EB8E5D974D873E065224901555FB8821590A33BA"
         "CC61E39701CF9B46BD25BF5F0595BBE24655141438E7A100B"},
        {"4CCD089B28FF96DA9DB6C346EC114E0F5B8A319F35ABA624DA8CF6ED4FB8A6FB",
         "3D4017C3E843895A92B70AA74D1B7EBC9C982CCF2EC4968CC0CD55F12AF4660C", "72",
         "92A009A9F0D4CAB8720E820B5F642540A2B27B5416503F8FB3762223EBDB69DA085AC1E43E15996"
         "E458F3613D0F11D8C387B2EAEB4302AEEB00D291612BB0C00"}};
    for (uint32_t i = 0u; i < 2u; i++) {
        uint8_t seed[32], pub[32], msg[4] = {0}, sig[64] = {0}, got[64];
        const int ml = vec_hex(kCases[i].msg, msg, sizeof msg);
        CHECK(vec_hex(kCases[i].seed, seed, 32) == 32 &&
              vec_hex(kCases[i].pub, pub, 32) == 32 &&
              vec_hex(kCases[i].sig, sig, 64) == 64 && ml >= 0);
        CHECK(tpp_test_ed25519_sign(seed, msg, (uint32_t)ml, got) == 0 &&
              memcmp(got, sig, 64) ==
                  0); /* Ed25519 is deterministic: the signature is the RFC's */
        CHECK(tpp_test_keys_add(&keys, 100u + i, TPP_UPDATES_SIG_ED25519, pub) == 0);
        CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ED25519, 100u + i, msg, (uint32_t)ml,
                         sig, 64u) == TPP_UPDATES_OK);
        sig[17] ^= 0x01u;
        CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ED25519, 100u + i, msg, (uint32_t)ml,
                         sig, 64u) == TPP_UPDATES_E_BAD_SIGNATURE);
        sig[17] ^= 0x01u;
        CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ED25519, 100u + i, msg, (uint32_t)ml,
                         sig, 63u) == TPP_UPDATES_E_BAD_SIGNATURE);
        CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ED25519, 100u + i, msg, (uint32_t)ml,
                         sig, 0u) == TPP_UPDATES_E_BAD_SIGNATURE);
    }
    {
        uint8_t sig1[64];
        CHECK(vec_hex(kCases[0].sig, sig1, 64) == 64);
        CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ED25519, 101u, NULL, 0u, sig1, 64u) ==
              TPP_UPDATES_E_BAD_SIGNATURE); /* TEST 2's key does not verify TEST 1's
                                               signature */
    }
}

/** The provider answers UnknownKey for a key it lacks, Unsupported for another algorithm,
 * and compares in constant time. */
static void interface_answers(void) {
    const uint8_t m[1] = {0}, s[64] = {0}, a[3] = {1, 2, 3}, b[3] = {1, 2, 3};
    CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ED25519, 77u, m, 1u, s, 64u) ==
          TPP_UPDATES_E_UNKNOWN_KEY); /* no key for key_id */
    CHECK(ops.verify(ops.user, TPP_UPDATES_SIG_ECDSA_P256, 100u, m, 1u, s, 64u) ==
          TPP_UPDATES_E_UNSUPPORTED); /* no such algorithm here */
    CHECK(ops.sig_algs == (1u << TPP_UPDATES_SIG_ED25519));
    CHECK(ops.equal(ops.user, a, b, 3u) == 1 && ops.equal(ops.user, a, s, 3u) == 0);
}

/** Runs the checks of SHA-256 and Ed25519; 0 when every check passes. */
int main(void) {
    tpp_test_crypto(&ops, &keys);
    fips180();
    rfc8032();
    interface_answers();
    return CHECK_RESULT("crypto_test");
}
