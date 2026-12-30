// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/blob.c The manifest of the active attempt in the store: the blob of
   184 bytes (attempt_id, the SignedManifest of 176 bytes, a CRC-32), written before the
   OFFERED record that names it (journal.md section 1), read back at a restart and at
   apply, where the signature is checked again (journal.md section 5).
   @ingroup updates_core */
#include <string.h>

#include "internal.h"

/** Reads 32 bits, little-endian. @param p the 4 bytes @return the value */
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/** Writes 32 bits, little-endian. @param p where the 4 bytes go @param v the value */
static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)((v >> (8 * i)) & 0xFFu);
    }
}

int32_t u_store_manifest(tpp_updates *u, uint32_t attempt_id, const uint8_t *body,
                         const uint8_t *sig, uint32_t key_id) {
    uint8_t b[TPP_UPDATES_BLOB_BYTES];
    put32(b, attempt_id);
    memcpy(b + 4, body, TPP_UPDATES_MANIFEST_BODY_BYTES);
    memcpy(b + 4 + 108, sig, TPP_UPDATES_MANIFEST_SIG_BYTES);
    put32(b + 4 + 172, key_id);
    put32(b + 180, tpp_updates_crc32(b, 180u));
    return u->cfg.store->blob_write(u->cfg.store->user, b, sizeof b);
}

int32_t u_load_manifest(tpp_updates *u, uint32_t attempt_id) {
    uint32_t len = 0u;
    int32_t rc =
        u->cfg.store->blob_read(u->cfg.store->user, u->blob, sizeof u->blob, &len);
    if (rc != TPP_UPDATES_OK) {
        return rc;
    }
    if (len != TPP_UPDATES_BLOB_BYTES ||
        get32(u->blob + 180) != tpp_updates_crc32(u->blob, 180u) ||
        get32(u->blob) != attempt_id) {
        return TPP_UPDATES_E_CORRUPT;
    }
    return tpp_updates_manifest_read(u->blob + 4, TPP_UPDATES_MANIFEST_BODY_BYTES,
                                     &u->man) == TPP_UPDATES_OK
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_CORRUPT;
}

uint32_t u_recheck_signature(tpp_updates *u) {
    const tpp_updates_crypto_ops *c = u->cfg.crypto;
    if (c->verify(c->user, u->man.sig_alg, get32(u->blob + 4 + 172), u->blob + 4,
                  TPP_UPDATES_MANIFEST_BODY_BYTES, u->blob + 4 + 108,
                  TPP_UPDATES_MANIFEST_SIG_BYTES) != TPP_UPDATES_OK) {
        return TPP_UPDATES_REASON_SIGNATURE_RECHECK;
    }
    /* the manifest of the store must be the one of the journal */
    if (c->equal(c->user, u->man.image_digest, u->rec.image_digest, 32u) != 1 ||
        u->man.image_size != u->rec.size) {
        return TPP_UPDATES_REASON_SIGNATURE_RECHECK;
    }
    return TPP_UPDATES_REASON_NONE;
}

uint32_t u_verify_step(tpp_updates *u) {
    const tpp_updates_crypto_ops *c = u->cfg.crypto;
    uint8_t buf[U_VERIFY_BLOCK], d[32];
    uint32_t n;
    if (!u->vstarted) {
        if (c->sha256_start(c->user, u->ctx) != TPP_UPDATES_OK) {
            return 3u;
        }
        u->vstarted = 1u;
        u->vpos = 0u;
    }
    n = u->man.image_size - u->vpos < U_VERIFY_BLOCK ? u->man.image_size - u->vpos
                                                     : U_VERIFY_BLOCK;
    if (u->cfg.slot->read(u->cfg.slot->user, u->vpos, buf, n) != TPP_UPDATES_OK ||
        c->sha256_update(c->user, u->ctx, buf, n) != TPP_UPDATES_OK) {
        return 3u;
    }
    u->vpos += n;
    if (u->vpos < u->man.image_size) {
        return 0u;
    }
    u->vstarted = 0u;
    if (c->sha256_finish(c->user, u->ctx, d) != TPP_UPDATES_OK) {
        return 3u;
    }
    return c->equal(c->user, d, u->man.image_digest, 32u) == 1 ? 1u : 2u;
}
