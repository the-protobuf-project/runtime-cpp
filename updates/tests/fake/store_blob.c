// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/store_blob.c The manifest blob of the fake store
 * (store_blob.h): one erase unit after both rings, its header written last.
 * @ingroup updates_tests */
#include "updates/tests/fake/store_blob.h"

#include <string.h>

/** The flash address of the blob, after both logs. */
static uint32_t blob_addr(const fake_store *s) {
    return s->base + (s->units[0] + s->units[1]) * s->flash->erase_size;
}

/** Store blob write: writes the blob with a header and CRC into its unit. */
int32_t fake_store_blob_write(void *user, const uint8_t *blob, uint32_t len) {
    fake_store *s = (fake_store *)user;
    const uint32_t addr = blob_addr(s), padded = (len + 15u) & ~15u;
    uint8_t h[16], buf[256];
    int32_t rc;
    if (len == 0u || padded > sizeof buf ||
        padded + FAKE_STORE_HEADER > s->flash->erase_size) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    rc = fake_flash_blank(s->flash, addr, s->flash->erase_size)
             ? 0
             : fake_flash_erase(s->flash, addr);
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
    h[0] = 'U', h[1] = 'P', h[2] = 'B',
    h[3] = 'L'; /* the header goes last: a cut leaves no blob, or the whole one */
    fake_store_put32(h + 4, len);
    fake_store_put32(h + 8, ~len);
    return fake_flash_program(s->flash, addr, h, 16u);
}

/** Store blob read: the blob when its header and CRC are whole; NotFound otherwise. */
int32_t fake_store_blob_read(void *user, uint8_t *out, uint32_t cap, uint32_t *len) {
    const fake_store *s = (const fake_store *)user;
    uint8_t h[16];
    uint32_t n;
    fake_flash_read(s->flash, blob_addr(s), h, 16u);
    if (memcmp(h, "UPBL", 4) != 0 ||
        fake_store_get32(h + 8) != ~fake_store_get32(h + 4)) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    n = fake_store_get32(h + 4);
    if (n > cap || n + FAKE_STORE_HEADER > s->flash->erase_size) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    *len = n;
    return fake_flash_read(s->flash, blob_addr(s) + FAKE_STORE_HEADER, out, n);
}
