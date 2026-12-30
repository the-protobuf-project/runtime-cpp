// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/store_blob.h What store.c and store_blob.c share: the reading
 * and writing of 32 bits, and the store functions of the blob. Not shipped.
 * @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_STORE_BLOB_H_
#define TPP_UPDATES_TESTS_FAKE_STORE_BLOB_H_

#include <stdint.h>

#include "updates/tests/fake/store.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Reads 32 bits, little-endian. */
static inline uint32_t fake_store_get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/** Writes 32 bits, little-endian. */
static inline void fake_store_put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)((v >> (8 * i)) & 0xFFu);
    }
}

/** Store blob write: writes the blob with a header and CRC into its unit. user is the
 * fake_store. */
int32_t fake_store_blob_write(void *user, const uint8_t *blob, uint32_t len);
/** Store blob read: the blob when its header and CRC are whole; NotFound otherwise. user
 * is the fake_store. */
int32_t fake_store_blob_read(void *user, uint8_t *out, uint32_t cap, uint32_t *len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_STORE_BLOB_H_ */
