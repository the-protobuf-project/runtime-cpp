// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/manifest.h
 * The manifest of a release: the fixed 108-byte body that is signed, its reading, the order of versions, and the checks that a device makes on an offer, in the
 * order of docs/updates/manifest.md section 3. The body travels as opaque bytes and is signed as it is (protobuf is not canonical); it is read here, never rebuilt.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_MANIFEST_H_
#define TPP_UPDATES_MANIFEST_H_

#include <stdint.h>

#include "tpp/updates/codes.h"
#include "tpp/updates/crypto.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of the manifest body: exactly this many, never more, never fewer. */
#define TPP_UPDATES_MANIFEST_BODY_BYTES 108u
/** Bytes of a signature of either algorithm (Ed25519: R and S; ECDSA P-256: r and s). */
#define TPP_UPDATES_MANIFEST_SIG_BYTES 64u
/** Bytes of a SignedManifest as the store keeps it: the body, the signature, and the key_id (4, little endian). */
#define TPP_UPDATES_MANIFEST_BYTES 176u
/** The failed attempts since a restart after which an offer is refused with TOO_MANY_FAILURES. */
#define TPP_UPDATES_MAX_FAILURES 5u

/** A version as MCUboot holds it: the four fields, major first, compared field by field. Never one 64-bit integer. */
typedef struct tpp_updates_version {
    /** @{ */ uint8_t major, minor; /**< the first two fields */ /** @} */
    uint16_t revision;                                           /**< the third field */
    uint32_t build;                                              /**< the fourth field, compared like the others */
} tpp_updates_version;

/** The body of a manifest read by its fields. */
typedef struct tpp_updates_manifest {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */                                     /** @} */
    /** @{ */ uint8_t layout, digest_alg, sig_alg, target; /**< layout 1; 1 is SHA-256; the signature algorithm; the image index, 0 in v1 */ /** @} */
    uint32_t image_size;                     /**< bytes of the image, 1 to the capacity of the slot */
    uint8_t image_digest[32];                /**< SHA-256 over image_size bytes as they are on the slot from offset 0 */
    tpp_updates_version version;             /**< the version of the image */
    tpp_updates_version min_current_version; /**< the running version must be at least this; all zero is no minimum */
    uint32_t security_version;               /**< the rollback counter, which only rises */
    uint32_t hw_mask;                        /**< bit n set: hardware revision n may take this image */
    uint8_t product_id[16];                  /**< must equal the device's product_id */
    uint8_t audience[16];                    /**< all zero for any device, else the device's audience id */
    uint32_t flags;                          /**< 0 in v1; a set bit is BAD_MANIFEST */
} tpp_updates_manifest;

/** What the device knows when it checks an offer. The core fills it from its configuration, the platform and the store. */
typedef struct tpp_updates_offer_facts {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    uint8_t product_id[16];                                                                              /**< the build family */
    uint8_t audience_id[16];                                                                             /**< this device's audience id, or zeros */
    uint32_t hw_rev;                                                                                     /**< hardware revision of this board, 0 to 31 */
    uint32_t slot_capacity;                                                                              /**< the most bytes an image may have */
    uint32_t security_floor;                                                                             /**< the lowest security_version accepted */
    uint32_t failures;                                                                                   /**< failed attempts since the last restart */
    tpp_updates_version running;                                                                         /**< the running version */
    tpp_updates_version last_version; /**< the to_version of the last confirmed attempt, valid when has_last is 1 */
    uint8_t last_digest[32];          /**< the image_digest of that attempt, valid when has_last is 1 */
    uint8_t has_last;                 /**< 1 when the last confirmed attempt is known; it counts only when last_version equals running */
    uint8_t trial_capable;            /**< 1 when the platform can boot a slot once on trial */
    uint8_t attempt_active;           /**< 1 when an attempt has not ended */
    uint8_t confirmed;                /**< 1 when the running image is confirmed */
    uint8_t gate;                     /**< the answer of the precheck hook: 0 OK, 1 BUSY, 2 BATTERY_LOW */
    uint8_t reserved[3];              /**< zero */
} tpp_updates_offer_facts;

/** Reads the 108 bytes by the table of manifest.md section 1, whether or not the checks would accept them. INVALID_ARGUMENT when len is not 108 or a pointer is NULL. @param body the body @param len its length, 108 @param out receives the manifest @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_manifest_read(const uint8_t *body, uint32_t len, tpp_updates_manifest *out);
/** Writes m as the 108 bytes of the body (the inverse of tpp_updates_manifest_read for every field). INVALID_ARGUMENT for a NULL pointer. @param m the manifest @param out receives the 108 bytes @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_manifest_write(const tpp_updates_manifest *m, uint8_t out[108]);
/** Reads a version from 8 bytes: major, minor, revision (2 bytes) and build (4 bytes), little endian. @param bytes the 8 bytes @return the version */
tpp_updates_version tpp_updates_version_read(const uint8_t bytes[8]);
/** Compares two versions field by field, major first: -1 when a is lower, 0 when equal, 1 when a is higher. @param a one version @param b the other @return -1 when a is lower, 0 when equal, 1 when a is higher */
int32_t tpp_updates_version_compare(const tpp_updates_version *a, const tpp_updates_version *b);

/**
 * The checks of manifest.md section 3 in their order; the first that fails gives the reason. Returns a tpp_updates_reason: TPP_UPDATES_REASON_NONE means accepted.
 * out receives the reading of the body when step 2 passed (it is not touched before). The signature is checked only after steps 1 to 5, through crypto.
 @param facts what the device knows of itself @param crypto the crypto that checks the signature @param body the manifest body @param body_len its length @param key_id the key of the signature @param sig the signature @param sig_len its length @param out receives the reading of the body @return TPP_UPDATES_REASON_NONE when accepted, else the reason of the first check that failed */
uint32_t tpp_updates_manifest_check(const tpp_updates_offer_facts *facts, const tpp_updates_crypto_ops *crypto, const uint8_t *body, uint32_t body_len,
                                    uint32_t key_id, const uint8_t *sig, uint32_t sig_len, tpp_updates_manifest *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_MANIFEST_H_ */
