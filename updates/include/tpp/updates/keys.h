// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/keys.h
 * The form of a product's key table and the rule that keeps a test key out of a product (signing.md,). The test keys of the tests are the public keys of RFC 8032
 * section 7.1; their key ids are 4294967280 (0xFFFFFFF0) and above, and no product's table may hold one. The core has no key table: the application's verify function looks the
 * key id up (crypto.h). A product writes its table with TPP_UPDATES_KEY and the build runs updates/adaptors/check_keys.sh on the file, which fails when an id is a test id or is
 * not a number that it can read. No key is created or stored by any file of this member.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_KEYS_H_
#define TPP_UPDATES_KEYS_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The lowest key id that is a test key: 4294967280. A product's table has no id from here up. */
#define TPP_UPDATES_TEST_KEY_ID_MIN 4294967280u

/** One row of a key table: the key id of the manifest, the signature algorithm it is for (TPP_UPDATES_SIG_*), and the public key bytes. */
typedef struct tpp_updates_key_entry {
    uint32_t key_id;        /**< the key id that a manifest names */
    uint32_t alg;           /**< the algorithm this key is for: a key is never taken for another algorithm */
    const uint8_t *key;     /**< the public key, in the form that the application's verify takes */
    uint32_t key_len;       /**< bytes of key */
    uint32_t reserved;      /**< zero; keeps the count of uint32_t members even (no padding on 64 bits) */
} tpp_updates_key_entry;

/** A row of a key table. The id must be a number written out (decimal or 0x hex), so that check_keys.sh can read it: a name or an expression is refused. */
#define TPP_UPDATES_KEY(id, alg, key, len) { (uint32_t)(id), (uint32_t)(alg), (key), (uint32_t)(len), 0u }

/** 1 when id is a test key id. @param id the key id @return 1 when it is at least TPP_UPDATES_TEST_KEY_ID_MIN, else 0 */
static inline int tpp_updates_key_id_is_test(uint32_t id) { return id >= TPP_UPDATES_TEST_KEY_ID_MIN; }

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_KEYS_H_ */
