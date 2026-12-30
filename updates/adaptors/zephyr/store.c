// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/zephyr/store.c
 * The store table over NVS of Zephyr (fs/nvs.h). NOT RUN (see tpp_updates_zephyr.h). A
 * ring is 8 cells for the journal and 16 for the history; the id of the cell with
 * sequence number q is TPP_UPDATES_ZEPHYR_NVS_BASE (journal) or the base plus 0x20
 * (history), plus q modulo the ring size; its value is q (4 bytes, little endian) and the
 * 96 bytes of the cell. One nvs_write is one append: NVS writes an entry whole or it is
 * not there after a cut (the NVS documentation, not run here). The manifest is the entry
 * base plus 0x40. The ids are 16 bit: the application keeps this range free.
 * @ingroup updates_adaptors */
#include <errno.h>
#include <string.h>

#include "zephyr_map.h"

#ifndef TPP_UPDATES_ZEPHYR_NVS_BASE
/** The first NVS id of the adaptor: the ids base to base + 0x40 are its own. */
#define TPP_UPDATES_ZEPHYR_NVS_BASE 0x7400u
#endif
/** The bytes of an NVS value: the sequence number (4 bytes, little-endian), then the cell
 * of 96 bytes. */
#define VALUE 100u

/** The number of NVS entries of a log: 16 for the history, 8 for the journal. @param log
 * a tpp_updates_log @return the number */
static uint32_t cells(uint32_t log) {
    return log == TPP_UPDATES_LOG_HISTORY ? 16u : 8u;
}
/** The NVS id that holds sequence number q of a log: the logs are rings of cells()
 * entries. @param log a tpp_updates_log @param q the sequence number @return the id */
static uint16_t id_of(uint32_t log, uint32_t q) {
    return (uint16_t)(TPP_UPDATES_ZEPHYR_NVS_BASE +
                      (log == TPP_UPDATES_LOG_HISTORY ? 0x20u : 0u) + q % cells(log));
}
/** The sequence number at the start of a stored value (little-endian). @param v the value
 * @return the sequence number */
static uint32_t seq_of(const uint8_t v[VALUE]) {
    return (uint32_t)v[0] | (uint32_t)v[1] << 8 | (uint32_t)v[2] << 16 |
           (uint32_t)v[3] << 24;
}

/** Finds the newest sequence number of a log once, by reading each of its entries.
 * @param z the adaptor @param log a tpp_updates_log @return OK, or IO */
static int32_t scan(tpp_updates_zephyr *z, uint32_t log) {
    uint8_t v[VALUE];
    uint32_t best = 0u;
    if (z->scanned[log]) {
        return TPP_UPDATES_OK;
    }
    for (uint32_t i = 0u; i < cells(log); i++) {
        const ssize_t n = nvs_read(z->fs, id_of(log, i), v, VALUE);
        if (n == -ENOENT) {
            continue;
        }
        if (n != (ssize_t)VALUE) {
            return TPP_UPDATES_E_IO;
        }
        if (seq_of(v) > best) {
            best = seq_of(v);
        }
    }
    z->newest[log] = best, z->scanned[log] = 1u;
    return TPP_UPDATES_OK;
}

/** Store append: writes cell as the next entry of a log, over the oldest when the ring is
 * full. @param u the adaptor (a tpp_updates_zephyr) @param log a tpp_updates_log
 * @param cell the cell @return OK, or IO */
static int32_t t_append(void *u, uint32_t log, const uint8_t cell[96]) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    uint8_t v[VALUE];
    uint32_t q;
    if (log > 1u || scan(z, log) != TPP_UPDATES_OK) {
        return TPP_UPDATES_E_IO;
    }
    q = z->newest[log] + 1u;
    v[0] = (uint8_t)q, v[1] = (uint8_t)(q >> 8), v[2] = (uint8_t)(q >> 16),
    v[3] = (uint8_t)(q >> 24);
    memcpy(v + 4, cell, 96u);
    if (nvs_write(z->fs, id_of(log, q), v, VALUE) < 0) {
        return TPP_UPDATES_E_IO; /* 0 is also returned when the same data is already there
                                  */
    }
    z->newest[log] = q;
    return TPP_UPDATES_OK;
}

/** Store read: the entry index places back from the newest (0 is the newest); NotFound
 * past the oldest. @param u the adaptor (a tpp_updates_zephyr) @param log a
 * tpp_updates_log @param index places back from the newest @param cell where the cell
 * goes @return OK, NOT_FOUND, or IO */
static int32_t t_read(void *u, uint32_t log, uint32_t index, uint8_t cell[96]) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    uint8_t v[VALUE];
    ssize_t n;
    if (log > 1u || scan(z, log) != TPP_UPDATES_OK) {
        return TPP_UPDATES_E_IO;
    }
    if (index >= cells(log) || index >= z->newest[log]) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    n = nvs_read(z->fs, id_of(log, z->newest[log] - index), v, VALUE);
    if (n == -ENOENT) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    if (n != (ssize_t)VALUE) {
        return TPP_UPDATES_E_IO;
    }
    if (seq_of(v) != z->newest[log] - index) {
        return TPP_UPDATES_E_NOT_FOUND; /* the cell was overwritten by a newer one */
    }
    memcpy(cell, v + 4, 96u);
    return TPP_UPDATES_OK;
}

/** Store blob write: keeps the one blob of the core in its own NVS entry. @param u the
 * adaptor (a tpp_updates_zephyr) @param blob the bytes @param len how many @return OK, or
 * IO */
static int32_t t_blob_w(void *u, const uint8_t *blob, uint32_t len) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    return nvs_write(z->fs, (uint16_t)(TPP_UPDATES_ZEPHYR_NVS_BASE + 0x40u), blob, len) >=
                   0
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

/** Store blob read: the blob, cut to cap bytes; NotFound when none was written. @param u
 * the adaptor (a tpp_updates_zephyr) @param out where the bytes go @param cap its room
 * @param len the bytes read @return OK, NOT_FOUND, or IO */
static int32_t t_blob_r(void *u, uint8_t *out, uint32_t cap, uint32_t *len) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    const ssize_t n =
        nvs_read(z->fs, (uint16_t)(TPP_UPDATES_ZEPHYR_NVS_BASE + 0x40u), out, cap);
    if (n == -ENOENT) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    if (n < 0) {
        return TPP_UPDATES_E_IO;
    }
    *len = (uint32_t)n < cap
               ? (uint32_t)n
               : cap; /* nvs_read gives the length of the entry, not of what it copied */
    return TPP_UPDATES_OK;
}

void tpp_updates_zephyr_store(tpp_updates_zephyr *z, tpp_updates_store_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->user = z;
    out->log_append = t_append, out->log_read = t_read, out->blob_write = t_blob_w,
    out->blob_read = t_blob_r;
}
