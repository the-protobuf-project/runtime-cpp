// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/journal.c The record of the journal: the cell of 96 bytes, its
 * CRC-32, and the order of records (journal.md section 2). @ingroup updates_core */
#include <string.h>

#include "tpp/updates/journal.h"

/** Reads 32 bits, little-endian. @param p the 4 bytes @return the value */
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

/** Writes 32 bits, little-endian. @param p where the 4 bytes go @param v the value */
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/** Writes a version in its 8-byte stored form: major, minor, revision (16 bits) and build
 * (32 bits). @param p where the 8 bytes go @param v the version */
static void put_version(uint8_t *p, const tpp_updates_version *v) {
    p[0] = v->major;
    p[1] = v->minor;
    p[2] = (uint8_t)(v->revision & 0xFFu);
    p[3] = (uint8_t)(v->revision >> 8);
    put32(p + 4, v->build);
}

uint32_t tpp_updates_crc32(const uint8_t *data, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0u; i < len; i++) {
        crc ^= data[i];
        for (int k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

void tpp_updates_record_encode(const tpp_updates_record *r, uint8_t cell[96]) {
    static const uint8_t magic[4] = {'U', 'P', 'J',
                                     'R'}; /* bytes, not text: no zero byte at the end */
    memcpy(cell, magic, sizeof magic);
    put32(cell + 4, r->seq);
    put32(cell + 8, r->attempt_id);
    cell[12] = r->layout;
    cell[13] = r->state;
    cell[14] = r->reason;
    cell[15] = r->slot;
    put32(cell + 16, r->offset);
    put32(cell + 20, r->size);
    memcpy(cell + 24, r->image_digest, 32);
    put_version(cell + 56, &r->to_version);
    put_version(cell + 64, &r->from_version);
    put32(cell + 72, r->security_version);
    put32(cell + 76, r->uptime_s);
    put32(cell + 80, r->flags);
    put32(cell + 84, r->security_floor);
    memcpy(cell + 88, r->image_tag, 4);
    put32(cell + 92, tpp_updates_crc32(cell, 92u));
}

uint32_t tpp_updates_record_decode(const uint8_t cell[96], tpp_updates_record *out) {
    if (memcmp(cell, "UPJR", 4) != 0) {
        return TPP_UPDATES_CELL_EMPTY;
    }
    if (get32(cell + 92) != tpp_updates_crc32(cell, 92u) || cell[12] == 0u) {
        return TPP_UPDATES_CELL_TORN;
    }
    memset(out, 0, sizeof *out);
    out->seq = get32(cell + 4);
    out->attempt_id = get32(cell + 8);
    out->layout = cell[12];
    out->state = cell[13];
    out->reason = cell[14];
    out->slot = cell[15];
    out->offset = get32(cell + 16);
    out->size = get32(cell + 20);
    memcpy(out->image_digest, cell + 24, 32);
    out->to_version = tpp_updates_version_read(cell + 56);
    out->from_version = tpp_updates_version_read(cell + 64);
    out->security_version = get32(cell + 72);
    out->uptime_s = get32(cell + 76);
    out->flags = get32(cell + 80);
    out->security_floor = get32(cell + 84);
    memcpy(out->image_tag, cell + 88, 4);
    return TPP_UPDATES_CELL_VALID;
}

void tpp_updates_record_effective(const tpp_updates_record *r, uint32_t *state,
                                  uint32_t *reason) {
    const int known =
        r->state >= TPP_UPDATES_STATE_OFFERED && r->state <= TPP_UPDATES_STATE_FAILED;
    *state = known ? r->state : (uint32_t)TPP_UPDATES_STATE_FAILED;
    *reason = known ? r->reason : (uint32_t)TPP_UPDATES_REASON_STORE_ERROR;
}

int32_t tpp_updates_seq_newer(uint32_t a, uint32_t b) {
    const uint32_t d = a - b;
    if (d >= 1u && d <= 0x7FFFFFFFu) {
        return 1;
    }
    if ((b - a) >= 1u && (b - a) <= 0x7FFFFFFFu) {
        return -1;
    }
    return 0;
}

int32_t tpp_updates_log_newest(tpp_updates_cell_reader read, void *ctx,
                               uint32_t max_cells, tpp_updates_record *out,
                               uint32_t *index) {
    uint8_t cell[96], best[96];
    tpp_updates_record r;
    uint32_t best_at = 0u;
    int have = 0;
    for (uint32_t i = 0u; i < max_cells && read(ctx, i, cell) == TPP_UPDATES_OK;
         i++) { /* pass 1: a candidate */
        if (tpp_updates_record_decode(cell, &r) != TPP_UPDATES_CELL_VALID) {
            continue;
        }
        if (!have ||
            (memcmp(cell, best, 96) != 0 && tpp_updates_seq_newer(r.seq, out->seq) > 0)) {
            memcpy(best, cell, 96);
            *out = r;
            best_at = i;
            have = 1;
        }
    }
    if (!have) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    for (uint32_t i = 0u; i < max_cells && read(ctx, i, cell) == TPP_UPDATES_OK;
         i++) { /* pass 2: newer than every other valid cell */
        if (tpp_updates_record_decode(cell, &r) != TPP_UPDATES_CELL_VALID ||
            memcmp(cell, best, 96) == 0) {
            continue;
        }
        if (tpp_updates_seq_newer(out->seq, r.seq) != 1) {
            return TPP_UPDATES_E_CORRUPT;
        }
    }
    *index = best_at;
    return TPP_UPDATES_OK;
}
