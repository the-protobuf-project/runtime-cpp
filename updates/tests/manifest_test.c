// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/manifest_test.c The manifest codec beyond the vector file: the
 * reading and writing are inverse, a body is exactly 108 bytes, the version order is four
 * unsigned fields. @ingroup updates_tests */
#include <stdio.h>
#include <string.h>

#include "tpp/updates/manifest.h"

static int failures;
#define CHECK(c)                                        \
    do {                                                \
        if (!(c)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #c); \
            failures++;                                 \
        }                                               \
    } while (0)

/** A manifest read and written again gives the same bytes. */
static void roundtrip(void) {
    uint8_t body[108], again[108];
    tpp_updates_manifest m;
    for (unsigned i = 0u; i < sizeof body; i++) {
        body[i] = (uint8_t)(i * 7u + 3u);
    }
    CHECK(tpp_updates_manifest_read(body, 108u, &m) == 0);
    CHECK(tpp_updates_manifest_write(&m, again) == 0);
    CHECK(memcmp(body + 8, again + 8, 100) ==
          0); /* the magic is written, not read: bytes 0 to 7 are TPPUMNF1 */
    CHECK(memcmp(again, "TPPUMNF1", 8) == 0);
    CHECK(m.version.major == body[48] &&
          m.version.revision == (uint16_t)(body[50] | (body[51] << 8)));
}

/** A manifest of any length but 108 is refused. */
static void lengths(void) {
    uint8_t body[200] = {0};
    tpp_updates_manifest m;
    CHECK(tpp_updates_manifest_read(body, 0u, &m) != 0);
    CHECK(tpp_updates_manifest_read(body, 107u, &m) != 0);
    CHECK(tpp_updates_manifest_read(body, 108u, &m) == 0);
    CHECK(tpp_updates_manifest_read(body, 109u, &m) != 0);
    CHECK(tpp_updates_manifest_read(NULL, 108u, &m) != 0);
}

/** Versions compare as unsigned numbers, field by field. */
static void versions(void) {
    const uint8_t a[8] = {128u, 0u, 0u, 0u, 0u, 0u, 0u, 0u},
                  b[8] = {127u, 255u, 255u, 255u, 255u, 255u, 255u, 255u};
    const uint8_t c[8] = {1u, 2u, 3u, 0u, 0u, 0u, 0u, 128u},
                  d[8] = {1u, 2u, 3u, 0u, 255u, 255u, 255u, 127u};
    tpp_updates_version va = tpp_updates_version_read(a),
                        vb = tpp_updates_version_read(b),
                        vc = tpp_updates_version_read(c),
                        vd = tpp_updates_version_read(d);
    CHECK(tpp_updates_version_compare(&va, &vb) ==
          1); /* major 128 is above 127, not a negative number */
    CHECK(tpp_updates_version_compare(&vb, &va) == -1);
    CHECK(tpp_updates_version_compare(&vc, &vd) == 1); /* build 2^31 is above 2^31 - 1 */
    CHECK(tpp_updates_version_compare(&va, &va) == 0);
    CHECK(vc.revision == 3u && vc.build == 0x80000000u);
}

/** Runs the checks of the manifest; 0 when every check passes. */
int main(void) {
    roundtrip();
    lengths();
    versions();
    printf("manifest_test: %s\n", failures == 0 ? "PASS" : "FAIL");
    return failures == 0 ? 0 : 1;
}
