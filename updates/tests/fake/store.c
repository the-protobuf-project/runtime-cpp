// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/store.c The fake store; see store.h. Unit header: "UPST", the unit number (rises by 1 along the ring), CRC-32 of those 8 bytes, 4 zero bytes. @ingroup updates_tests */
#include "updates/tests/fake/store.h"

#include <string.h>

#include "tpp/updates/journal.h"

#define CELL 96u

/** Reads 32 bits, little-endian. */
static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/** Writes 32 bits, little-endian. */
static void put32(uint8_t *p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)((v >> (8 * i)) & 0xFFu);
    }
}

/** The flash address of erase unit u of a log (the journal first, then the history). */
static uint32_t unit_addr(const fake_store *s, uint32_t log, uint32_t u) {
    return s->base + ((log == 0u ? 0u : s->units[0]) + u) * s->flash->erase_size;
}

/* The unit number of a unit whose header is valid; 0 and false otherwise. */
static int header(const fake_store *s, uint32_t addr, uint32_t *seq) {
    uint8_t h[16];
    fake_flash_read(s->flash, addr, h, 16u);
    if (memcmp(h, "UPST", 4) != 0 || get32(h + 8) != tpp_updates_crc32(h, 8u)) {
        return 0;
    }
    *seq = get32(h + 4);
    return 1;
}

/* The cells of a unit that are not erased, counted from the first (cells are written in order). */
static uint32_t used(const fake_store *s, uint32_t addr) {
    uint32_t n = 0u;
    while (n < s->cells_per_unit && !fake_flash_blank(s->flash, addr + FAKE_STORE_HEADER + n * CELL, CELL)) {
        n++;
    }
    return n;
}

/* The unit that holds the newest cell: the valid header with the newest unit number. */
static int current(const fake_store *s, uint32_t log, uint32_t *u, uint32_t *seq) {
    int found = 0;
    for (uint32_t i = 0u; i < s->units[log]; i++) {
        uint32_t q;
        if (!header(s, unit_addr(s, log, i), &q)) {
            continue;
        }
        if (!found || tpp_updates_seq_newer(q, *seq) > 0) {
            *u = i, *seq = q, found = 1;
        }
    }
    return found;
}

/** Store append: writes cell after the newest one with a header and CRC, erasing the oldest unit when the ring needs it; a power cut can hit any write. */
static int32_t log_append(void *user, uint32_t log, const uint8_t cell[96]) {
    fake_store *s = (fake_store *)user;
    uint32_t u = 0u, seq = 0u, addr, n = 0u;
    uint8_t h[16];
    int32_t rc;
    if (log > 1u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (current(s, log, &u, &seq)) {
        n = used(s, unit_addr(s, log, u));
        if (n < s->cells_per_unit) {
            return fake_flash_program(s->flash, unit_addr(s, log, u) + FAKE_STORE_HEADER + n * CELL, cell, CELL);
        }
        u = (u + 1u) % s->units[log]; /* the ring goes on in the next unit, which is erased now: the newest cell is in the unit that is full */
        seq++;
    } else {
        u = 0u;
        seq = 1u;
    }
    addr = unit_addr(s, log, u);
    rc = fake_flash_blank(s->flash, addr, s->flash->erase_size) ? 0 : fake_flash_erase(s->flash, addr);
    if (rc != 0) {
        return rc;
    }
    memset(h, 0, sizeof h);
    h[0] = 'U', h[1] = 'P', h[2] = 'S', h[3] = 'T';
    put32(h + 4, seq);
    put32(h + 8, tpp_updates_crc32(h, 8u));
    rc = fake_flash_program(s->flash, addr, h, 16u);
    if (rc != 0) {
        return rc;
    }
    return fake_flash_program(s->flash, addr + FAKE_STORE_HEADER, cell, CELL);
}

/** Store read: the cell index places back from the newest; NotFound past the oldest that is whole. */
static int32_t log_read(void *user, uint32_t log, uint32_t index, uint8_t cell[96]) {
    const fake_store *s = (const fake_store *)user;
    uint32_t u, seq;
    if (log > 1u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!current(s, log, &u, &seq)) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    for (uint32_t k = 0u; k < s->units[log]; k++) { /* newest unit first, then the units before it in order */
        const uint32_t addr = unit_addr(s, log, (u + s->units[log] - k) % s->units[log]);
        uint32_t q, n;
        if (!header(s, addr, &q) || q != seq - k) {
            break;
        }
        n = used(s, addr);
        if (index < n) {
            return fake_flash_read(s->flash, addr + FAKE_STORE_HEADER + (n - 1u - index) * CELL, cell, CELL);
        }
        index -= n;
    }
    return TPP_UPDATES_E_NOT_FOUND;
}

/** The flash address of the blob, after both logs. */
static uint32_t blob_addr(const fake_store *s) {
    return s->base + (s->units[0] + s->units[1]) * s->flash->erase_size;
}

/** Store blob write: writes the blob with a header and CRC into its unit. */
static int32_t blob_write(void *user, const uint8_t *blob, uint32_t len) {
    fake_store *s = (fake_store *)user;
    const uint32_t addr = blob_addr(s), padded = (len + 15u) & ~15u;
    uint8_t h[16], buf[256];
    int32_t rc;
    if (len == 0u || padded > sizeof buf || padded + FAKE_STORE_HEADER > s->flash->erase_size) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    rc = fake_flash_blank(s->flash, addr, s->flash->erase_size) ? 0 : fake_flash_erase(s->flash, addr);
    if (rc != 0) {
        return rc;
    }
    memset(buf, 0, sizeof buf);
    memcpy(buf, blob, len);
    rc = fake_flash_program(s->flash, addr + FAKE_STORE_HEADER, buf, padded);
    if (rc != 0) {
        return rc;
    }
    memset(h, 0, sizeof h);
    h[0] = 'U', h[1] = 'P', h[2] = 'B', h[3] = 'L'; /* the header goes last: a cut leaves no blob, or the whole one */
    put32(h + 4, len);
    put32(h + 8, ~len);
    return fake_flash_program(s->flash, addr, h, 16u);
}

/** Store blob read: the blob when its header and CRC are whole; NotFound otherwise. */
static int32_t blob_read(void *user, uint8_t *out, uint32_t cap, uint32_t *len) {
    const fake_store *s = (const fake_store *)user;
    uint8_t h[16];
    uint32_t n;
    fake_flash_read(s->flash, blob_addr(s), h, 16u);
    if (memcmp(h, "UPBL", 4) != 0 || get32(h + 8) != ~get32(h + 4)) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    n = get32(h + 4);
    if (n > cap || n + FAKE_STORE_HEADER > s->flash->erase_size) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    *len = n;
    return fake_flash_read(s->flash, blob_addr(s) + FAKE_STORE_HEADER, out, n);
}

/** Bytes of flash that a store with these rings needs: both rings and one unit for the blob. */
uint32_t fake_store_bytes(const fake_flash *flash, uint32_t journal_units, uint32_t history_units) {
    return (journal_units + history_units + 1u) * flash->erase_size;
}

/** The most cells that ring log always keeps: one unit fewer than it has, full. */
uint32_t fake_store_keeps(const fake_store *s, uint32_t log) {
    return (s->units[log] - 1u) * s->cells_per_unit;
}

/** Makes the store over the area at base of the flash; 0, or -1 for a bad geometry. */
int fake_store_init(fake_store *s, fake_flash *flash, uint32_t base, uint32_t journal_units, uint32_t history_units) {
    memset(s, 0, sizeof *s);
    if (journal_units < 2u || history_units < 2u || flash->erase_size < FAKE_STORE_HEADER + CELL || flash->write_unit != 16u ||
        base % flash->erase_size != 0u) {
        return -1;
    }
    if (base + fake_store_bytes(flash, journal_units, history_units) > flash->size) {
        return -1;
    }
    s->flash = flash;
    s->base = base;
    s->units[0] = journal_units;
    s->units[1] = history_units;
    s->cells_per_unit = (flash->erase_size - FAKE_STORE_HEADER) / CELL;
    s->ops.struct_size = (uint32_t)sizeof s->ops;
    s->ops.abi_version = TPP_UPDATES_ABI_VERSION;
    s->ops.user = s;
    s->ops.log_append = log_append;
    s->ops.log_read = log_read;
    s->ops.blob_write = blob_write;
    s->ops.blob_read = blob_read;
    return 0;
}
