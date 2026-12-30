// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/examples/sign_main.c The test tool of the examples: makes a test image
   and signs its manifest with the RFC 8032 section 7.1 TEST 1 key. THAT KEY IS PUBLIC,
   printed in the RFC, and is for tests only: whoever holds this file can sign for the
   fake device. No product key is made or kept here. Usage: updates_sign image OUT SIZE
   SEED                     writes SIZE bytes that depend on SEED updates_sign manifest
   IMAGE OUT VERSION [SECURITY]   writes the key id (4 bytes, little endian), the 108-byte
   body and the 64-byte signature; VERSION is a.b.c.d @ingroup updates_examples */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "tpp/updates/manifest.h"
#include "updates/tests/crypto/openssl_crypto.h"
#include "updates/tests/fake/dev.h"

static const uint8_t kSeed[32] = {0x9d, 0x61, 0xb1, 0x9d, 0xef, 0xfd, 0x5a, 0x60, 0xba,
                                  0x84, 0x4a, 0xf4, 0x92, 0xec, 0x2c, 0xc4, 0x44, 0x49,
                                  0xc5, 0x69, 0x7b, 0x32, 0x69, 0x19, 0x70, 0x3b, 0xac,
                                  0x03, 0x1c, 0xae, 0x7f, 0x60}; /* RFC 8032 section 7.1,
                                                                    TEST 1: a published
                                                                    test key */
static uint8_t g_image[1u << 20];

/** Writes a test image of size bytes made from seed to out; 0 when it was written. */
static int make_image(const char *out, uint32_t size, uint32_t seed) {
    if (size == 0u || size > sizeof g_image) {
        return 1;
    }
    for (uint32_t i = 0u; i < size; i++) {
        g_image[i] = (uint8_t)(i * 13u + (i >> 8) + 5u + seed * 31u);
    }
    FILE *f = fopen(out, "wb");
    if (f == NULL) {
        return 1;
    }
    const size_t n = fwrite(g_image, 1, size, f);
    return fclose(f) == 0 && n == size ? 0 : 1;
}

/* "a.b.c.d" into its four numbers; 0 when it is anything else. */
static int parse_version(const char *w, unsigned long v[4]) {
    for (int i = 0; i < 4; i++) {
        char *end = NULL;
        v[i] = strtoul(w, &end, 10);
        if (end == w || *end != (i < 3 ? '.' : '\0')) {
            return 0;
        }
        w = end + 1;
    }
    return v[0] <= 0xFFu && v[1] <= 0xFFu && v[2] <= 0xFFFFu && v[3] <= 0xFFFFFFFFu;
}

/** Writes a manifest for image, signed with the test key, to out; 0 when it was written.
 */
static int make_manifest(const char *image, const char *out, const char *version,
                         uint32_t security) {
    tpp_updates_manifest m;
    tpp_updates_crypto_ops crypto;
    tpp_test_keys keys = {0};
    uint8_t ctx[TPP_UPDATES_SHA256_CTX_MAX], body[108], sig[64],
        key[4] = {0xF0, 0xFF, 0xFF, 0xFF}; /* FAKE_KEY_ID 4294967280, a test key id */
    unsigned long v[4];
    FILE *f = fopen(image, "rb");
    const size_t n = f == NULL ? 0u : fread(g_image, 1, sizeof g_image, f);
    if (f != NULL) {
        (void)fclose(f);
    }
    if (n == 0u || !parse_version(version, v)) {
        return 1;
    }
    tpp_test_crypto(&crypto, &keys);
    memset(&m, 0, sizeof m);
    m.struct_size = (uint32_t)sizeof m, m.abi_version = TPP_UPDATES_ABI_VERSION,
    m.layout = 1u, m.digest_alg = 1u, m.sig_alg = TPP_UPDATES_SIG_ED25519,
    m.image_size = (uint32_t)n;
    crypto.sha256_start(crypto.user, ctx),
        crypto.sha256_update(crypto.user, ctx, g_image, (uint32_t)n),
        crypto.sha256_finish(crypto.user, ctx, m.image_digest);
    m.version = (tpp_updates_version){(uint8_t)v[0], (uint8_t)v[1], (uint16_t)v[2],
                                      (uint32_t)v[3]},
    m.security_version = security, m.hw_mask = 0xFFFFu;
    memset(m.product_id, 0x50, 16);
    if (tpp_updates_manifest_write(&m, body) != 0 ||
        tpp_test_ed25519_sign(kSeed, body, 108u, sig) != 0) {
        return 1;
    }
    f = fopen(out, "wb");
    if (f == NULL) {
        return 1;
    }
    const int whole = fwrite(key, 1, 4, f) == 4 && fwrite(body, 1, 108, f) == 108 &&
                      fwrite(sig, 1, 64, f) == 64;
    return fclose(f) == 0 && whole ? 0 : 1;
}

/** Makes a test image or a signed test manifest, as the first argument says; 2 with the
 * usage for any other command line. */
int main(int argc, char **argv) {
    if (argc == 5 && strcmp(argv[1], "image") == 0) {
        return make_image(argv[2], (uint32_t)strtoul(argv[3], NULL, 10),
                          (uint32_t)strtoul(argv[4], NULL, 10));
    }
    if ((argc == 5 || argc == 6) && strcmp(argv[1], "manifest") == 0) {
        return make_manifest(argv[2], argv[3], argv[4],
                             argc == 6 ? (uint32_t)strtoul(argv[5], NULL, 10) : 3u);
    }
    (void)fprintf(
        stderr, "usage: %s image OUT SIZE SEED | manifest IMAGE OUT VERSION [SECURITY]\n",
        argv[0]);
    return 2;
}
