// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/manifest.c The manifest body: its reading and writing by the table
 * of manifest.md section 1, and the order of versions (section 4). The checks are in
 * check.c. @ingroup updates_core */
#include <string.h>

#include "tpp/updates/manifest.h"

/** The magic at the start of a manifest body, TPPUMNF1: bytes, not text, with no zero
 * byte at the end. */
static const uint8_t kMagic[8] = {'T', 'P', 'P', 'U', 'M', 'N', 'F', '1'};

/** Reads 32 bits, little-endian. @param p the 4 bytes @return the value */
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}
/** Reads 16 bits, little-endian. @param p the 2 bytes @return the value */
static uint16_t get16(const uint8_t *p) {
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

/** Writes 32 bits, little-endian. @param p where the 4 bytes go @param v the value */
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

tpp_updates_version tpp_updates_version_read(const uint8_t bytes[8]) {
    tpp_updates_version v;
    v.major = bytes[0];
    v.minor = bytes[1];
    v.revision = get16(bytes + 2);
    v.build = get32(bytes + 4);
    return v;
}

/** Writes a version in its 8-byte form: major, minor, revision (16 bits) and build (32
 * bits). @param v the version @param out where the 8 bytes go */
static void version_write(const tpp_updates_version *v, uint8_t *out) {
    out[0] = v->major;
    out[1] = v->minor;
    out[2] = (uint8_t)(v->revision & 0xFFu);
    out[3] = (uint8_t)(v->revision >> 8);
    put32(out + 4, v->build);
}

int32_t tpp_updates_version_compare(const tpp_updates_version *a,
                                    const tpp_updates_version *b) {
    if (a->major != b->major) {
        return a->major < b->major ? -1 : 1;
    }
    if (a->minor != b->minor) {
        return a->minor < b->minor ? -1 : 1;
    }
    if (a->revision != b->revision) {
        return a->revision < b->revision ? -1 : 1;
    }
    if (a->build != b->build) {
        return a->build < b->build ? -1 : 1;
    }
    return 0;
}

int32_t tpp_updates_manifest_read(const uint8_t *body, uint32_t len,
                                  tpp_updates_manifest *out) {
    if (body == NULL || out == NULL || len != TPP_UPDATES_MANIFEST_BODY_BYTES) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out;
    out->abi_version = TPP_UPDATES_ABI_VERSION;
    out->layout = body[8];
    out->digest_alg = body[9];
    out->sig_alg = body[10];
    out->target = body[11];
    out->image_size = get32(body + 12);
    memcpy(out->image_digest, body + 16, 32);
    out->version = tpp_updates_version_read(body + 48);
    out->min_current_version = tpp_updates_version_read(body + 56);
    out->security_version = get32(body + 64);
    out->hw_mask = get32(body + 68);
    memcpy(out->product_id, body + 72, 16);
    memcpy(out->audience, body + 88, 16);
    out->flags = get32(body + 104);
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_manifest_write(const tpp_updates_manifest *m, uint8_t out[108]) {
    if (m == NULL || out == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memcpy(out, kMagic, sizeof kMagic);
    out[8] = m->layout;
    out[9] = m->digest_alg;
    out[10] = m->sig_alg;
    out[11] = m->target;
    put32(out + 12, m->image_size);
    memcpy(out + 16, m->image_digest, 32);
    version_write(&m->version, out + 48);
    version_write(&m->min_current_version, out + 56);
    put32(out + 64, m->security_version);
    put32(out + 68, m->hw_mask);
    memcpy(out + 72, m->product_id, 16);
    memcpy(out + 88, m->audience, 16);
    put32(out + 104, m->flags);
    return TPP_UPDATES_OK;
}
