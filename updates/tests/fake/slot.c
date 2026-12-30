// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/slot.c The fake slot; see slot.h. The image side (the tag,
 * the read and the erase of the other slot) is in slot_image.c. @ingroup updates_tests */
#include "updates/tests/fake/slot.h"

#include <string.h>

#include "updates/tests/fake/slot_image.h"

/** Slot info: the size of a region, the erase size and write unit of the fake flash, and
 * its capabilities. */
static int32_t info(void *user, tpp_updates_slot_info *out) {
    const fake_slot *s = (const fake_slot *)user;
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out;
    out->abi_version = TPP_UPDATES_ABI_VERSION;
    out->capacity = s->region_bytes;
    out->erase_size = s->flash->erase_size;
    out->write_unit = 16u;
    out->slot = (uint8_t)(1u - s->boot->running);
    out->capabilities = s->no_resume ? 0u : TPP_UPDATES_SLOT_CAP_RESUME;
    return TPP_UPDATES_OK;
}

/** Slot begin: opens a write of size bytes, or resumes one at resume_at; BadState while
 * one is open, NoSpace when it does not fit. */
static int32_t begin(void *user, uint32_t size, uint32_t resume_at) {
    fake_slot *s = (fake_slot *)user;
    if (s->open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (size > s->region_bytes) {
        return TPP_UPDATES_E_NO_SPACE;
    }
    if (s->no_resume && resume_at != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (size == 0u || resume_at > size || resume_at % s->flash->erase_size != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    s->open = 1u;
    s->size = size;
    s->total = s->erased_to = resume_at; /* everything from resume_at on is erased as the
                                            writes reach it; below it is kept */
    s->nbuf = 0u;
    return TPP_UPDATES_OK;
}

/* Programs len bytes (a multiple of 16) at position pos of the region, erasing each unit
 * that they reach first. */
static int32_t program(fake_slot *s, uint32_t pos, const uint8_t *data, uint32_t len) {
    const uint32_t eu = s->flash->erase_size;
    int32_t rc;
    while (len > 0u) {
        const uint32_t n = len < eu - pos % eu ? len : eu - pos % eu;
        while (s->erased_to <= pos) {
            rc = fake_flash_erase(s->flash, fake_slot_base(s) + s->erased_to);
            if (rc != 0) {
                return rc;
            }
            s->erased_to += eu;
        }
        rc = fake_flash_program(s->flash, fake_slot_base(s) + pos, data, n);
        if (rc != 0) {
            return rc;
        }
        pos += n, data += n, len -= n;
    }
    return TPP_UPDATES_OK;
}

/** Slot write: appends len bytes at offset, buffering the bytes that do not fill a write
 * unit, as a real flash driver must. */
static int32_t write(void *user, uint32_t offset, const uint8_t *data, uint32_t len) {
    fake_slot *s = (fake_slot *)user;
    uint8_t tmp[16 + 496];
    uint32_t full, start;
    int32_t rc;
    if (!s->open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (offset != s->total || len == 0u || len > 496u || len > s->size - s->total) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (len % 16u != 0u && s->total + len != s->size) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memcpy(tmp, s->buf, s->nbuf);
    memcpy(tmp + s->nbuf, data, len);
    start = s->total - s->nbuf;
    full = (s->nbuf + len) / 16u * 16u;
    rc = full > 0u ? program(s, start, tmp, full) : 0;
    if (rc != 0) {
        return rc;
    }
    s->nbuf = s->nbuf + len - full;
    memcpy(s->buf, tmp + full, s->nbuf);
    s->total += len;
    return TPP_UPDATES_OK;
}

/** Slot sync: the bytes that are in the flash; the buffered partial unit is not, and is
 * never padded. */
static int32_t sync(void *user, uint32_t *durable) {
    const fake_slot *s = (const fake_slot *)user;
    if (!s->open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    *durable = s->total - s->nbuf; /* never pads: the partial unit is not durable */
    return TPP_UPDATES_OK;
}

/** Slot finish: pads and writes the last partial unit and closes the write. */
static int32_t finish(void *user) {
    fake_slot *s = (fake_slot *)user;
    uint8_t unit[16];
    int32_t rc;
    if (!s->open || s->total != s->size) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (s->nbuf > 0u) {
        memset(unit, 0xFF, sizeof unit);
        memcpy(unit, s->buf, s->nbuf);
        rc = program(s, s->total - s->nbuf, unit, 16u);
        if (rc != 0) {
            return rc;
        }
        s->nbuf = 0u;
    }
    s->open = 0u;
    return s->reject_finish ? TPP_UPDATES_E_REJECTED : TPP_UPDATES_OK;
}

/** Forgets the RAM state of the slot: no begin open, the partial unit lost. */
void fake_slot_reset(fake_slot *s) {
    s->open = s->nbuf = s->total = s->size = s->erased_to = 0u;
}

/** Makes the slot over the regions of the flash of boot; 0. */
int fake_slot_init(fake_slot *s, fake_boot *boot) {
    memset(s, 0, sizeof *s);
    s->boot = boot;
    s->flash = boot->flash;
    s->region_bytes = boot->region_bytes;
    s->ops.struct_size = (uint32_t)sizeof s->ops;
    s->ops.abi_version = TPP_UPDATES_ABI_VERSION;
    s->ops.user = s;
    s->ops.info = info;
    s->ops.begin = begin;
    s->ops.write = write;
    s->ops.sync = sync;
    s->ops.image_tag = fake_slot_image_tag;
    s->ops.read = fake_slot_read;
    s->ops.finish = finish;
    s->ops.erase = fake_slot_erase;
    return 0;
}
