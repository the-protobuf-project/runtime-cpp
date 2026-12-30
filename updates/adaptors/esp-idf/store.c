// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/esp-idf/store.c
 * The store table over NVS blobs. NOT RUN (see tpp_updates_esp.h). A ring is
 * TPP_UPDATES_ESP_RING cells for the journal and for the history; the key of the cell
 * with sequence number q is "j" or "h" and q modulo the ring size; its value is q (4
 * bytes, little endian) and the 96 bytes of the cell. One nvs_set_blob and nvs_commit
 * make one append: NVS replaces a blob whole or not at all (from the NVS documentation:
 * not run here), so a cut leaves the old newest cell, and no cell is ever torn. The
 * newest cell is the one of the largest q, found once and kept in the adaptor. The
 * manifest is one blob of its own.
 * @ingroup updates_adaptors */
#include <stdio.h>
#include <string.h>

#include "esp_map.h"
#include "tpp_updates_esp.h"

/** The cells of the ring of the journal. */
#define JOURNAL_CELLS 8u
/** The cells of the ring of the history. */
#define HISTORY_CELLS 16u
/** The bytes of an NVS value: the sequence number (4 bytes, little-endian), then the cell
 * of 96 bytes. */
#define VALUE 100u

/** The number of NVS keys of a log: HISTORY_CELLS or JOURNAL_CELLS. @param log a
 * tpp_updates_log @return the number */
static uint32_t cells(uint32_t log) {
    return log == TPP_UPDATES_LOG_HISTORY ? HISTORY_CELLS : JOURNAL_CELLS;
}

/** The NVS key of sequence number q of a log: "h" or "j" and the place in its ring, such
 * as "h07". @param out the key @param log a tpp_updates_log @param q the sequence number
 */
static void key(char out[8], uint32_t log, uint32_t q) {
    (void)snprintf(out, 8, "%c%02u", log == TPP_UPDATES_LOG_HISTORY ? 'h' : 'j',
                   (unsigned)(q % cells(log)));
}

/** The value of the cell with sequence q. @param e the adaptor @param log a
 * tpp_updates_log @param q the sequence number @param v the value @return 0 when it holds
 * that cell, NOT_FOUND when it does not (empty, or a newer or older one), IO on an error
 */
static int32_t load(tpp_updates_esp *e, uint32_t log, uint32_t q, uint8_t v[VALUE]) {
    char k[8];
    size_t len = VALUE;
    esp_err_t err;
    key(k, log, q);
    err = nvs_get_blob(e->nvs, k, v, &len);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    if (err != ESP_OK || len != VALUE) {
        return TPP_UPDATES_E_IO;
    }
    return ((uint32_t)v[0] | (uint32_t)v[1] << 8 | (uint32_t)v[2] << 16 |
            (uint32_t)v[3] << 24) == q
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_NOT_FOUND;
}

/** Finds the newest sequence number once: the largest q that any key of the ring holds.
 * @param e the adaptor @param log a tpp_updates_log @return OK, or IO */
static int32_t scan(tpp_updates_esp *e, uint32_t log) {
    uint8_t v[VALUE];
    uint32_t best = 0u;
    if (e->scanned[log]) {
        return TPP_UPDATES_OK;
    }
    for (uint32_t i = 0u; i < cells(log); i++) {
        char k[8];
        size_t len = VALUE;
        esp_err_t err;
        key(k, log, i);
        err = nvs_get_blob(e->nvs, k, v, &len);
        if (err == ESP_ERR_NVS_NOT_FOUND) {
            continue;
        }
        if (err != ESP_OK || len != VALUE) {
            return TPP_UPDATES_E_IO;
        }
        const uint32_t q = (uint32_t)v[0] | (uint32_t)v[1] << 8 | (uint32_t)v[2] << 16 |
                           (uint32_t)v[3] << 24;
        if (q > best) {
            best = q;
        }
    }
    e->newest[log] = best, e->scanned[log] = 1u;
    return TPP_UPDATES_OK;
}

/** Store append: writes cell as the next entry of a log and commits it, over the oldest
 * when the ring is full. @param u the adaptor (a tpp_updates_esp) @param log a
 * tpp_updates_log @param cell the cell @return OK, or IO */
static int32_t t_append(void *u, uint32_t log, const uint8_t cell[96]) {
    tpp_updates_esp *e = (tpp_updates_esp *)u;
    uint8_t v[VALUE];
    char k[8];
    const uint32_t q =
        (log > 1u || scan(e, log) != TPP_UPDATES_OK) ? 0u : e->newest[log] + 1u;
    if (q == 0u) {
        return TPP_UPDATES_E_IO;
    }
    v[0] = (uint8_t)q, v[1] = (uint8_t)(q >> 8), v[2] = (uint8_t)(q >> 16),
    v[3] = (uint8_t)(q >> 24);
    memcpy(v + 4, cell, 96u);
    key(k, log, q);
    if (nvs_set_blob(e->nvs, k, v, VALUE) != ESP_OK || nvs_commit(e->nvs) != ESP_OK) {
        return TPP_UPDATES_E_IO;
    }
    e->newest[log] = q;
    return TPP_UPDATES_OK;
}

/** Store read: the entry index places back from the newest (0 is the newest); NotFound
 * past the oldest. @param u the adaptor (a tpp_updates_esp) @param log a tpp_updates_log
 * @param index places back from the newest @param cell where the cell goes @return OK,
 * NOT_FOUND, or IO */
static int32_t t_read(void *u, uint32_t log, uint32_t index, uint8_t cell[96]) {
    tpp_updates_esp *e = (tpp_updates_esp *)u;
    uint8_t v[VALUE];
    int32_t rc;
    if (log > 1u || scan(e, log) != TPP_UPDATES_OK) {
        return TPP_UPDATES_E_IO;
    }
    if (index >= cells(log) || index >= e->newest[log]) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    rc = load(e, log, e->newest[log] - index, v);
    if (rc == TPP_UPDATES_OK) {
        memcpy(cell, v + 4, 96u);
    }
    return rc;
}

/** Store blob write: keeps the manifest blob of the core under the key "manifest",
 * committed. @param u the adaptor (a tpp_updates_esp) @param blob the bytes @param len
 * how many @return OK, or IO */
static int32_t t_blob_w(void *u, const uint8_t *blob, uint32_t len) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    return nvs_set_blob(e->nvs, "manifest", blob, len) == ESP_OK &&
                   nvs_commit(e->nvs) == ESP_OK
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

/** Store blob read: the manifest blob; NotFound when none was written. @param u the
 * adaptor (a tpp_updates_esp) @param out where the bytes go @param cap its room
 * @param len the bytes read @return OK, NOT_FOUND, or IO */
static int32_t t_blob_r(void *u, uint8_t *out, uint32_t cap, uint32_t *len) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    size_t n = cap;
    const esp_err_t err = nvs_get_blob(e->nvs, "manifest", out, &n);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    if (err != ESP_OK) {
        return TPP_UPDATES_E_IO;
    }
    *len = (uint32_t)n;
    return TPP_UPDATES_OK;
}

void tpp_updates_esp_store(tpp_updates_esp *e, tpp_updates_store_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->user = e;
    out->log_append = t_append, out->log_read = t_read, out->blob_write = t_blob_w,
    out->blob_read = t_blob_r;
}
