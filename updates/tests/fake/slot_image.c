// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/slot_image.c The image side of the fake slot: the tag, the
 * read and the erase of the other slot (slot_image.h). @ingroup updates_tests */
#include "updates/tests/fake/slot_image.h"

/** Slot tag: the first four bytes of the digest of the image in the other slot, or 0 when
 * it has none. */
int32_t fake_slot_image_tag(void *user, uint32_t *tag) {
    const fake_slot *s = (const fake_slot *)user;
    const fake_image *im =
        &s->boot->image[fake_boot_region(s->boot, 1u - s->boot->running)];
    const tpp_updates_crypto_ops *c = s->boot->crypto;
    uint8_t buf[256], d[32], ctx[TPP_UPDATES_SHA256_CTX_MAX];
    *tag = 0u;
    if (s->boot->no_tag) {
        return TPP_UPDATES_OK;
    }
    if (im->size == 0u || c->sha256_start(c->user, ctx) != 0) {
        return TPP_UPDATES_E_UNSUPPORTED;
    }
    for (uint32_t off = 0u; off < im->size;
         off += sizeof buf) { /* the hash that the platform keeps of the image it holds:
                                 of the content, size from its header */
        const uint32_t n =
            im->size - off < sizeof buf ? im->size - off : (uint32_t)sizeof buf;
        fake_flash_read(s->flash, fake_slot_base(s) + off, buf, n);
        c->sha256_update(c->user, ctx, buf, n);
    }
    c->sha256_finish(c->user, ctx, d);
    *tag = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16) |
           ((uint32_t)d[3] << 24);
    return TPP_UPDATES_OK;
}

/** Slot read: len bytes of the other slot at offset; InvalidArgument past its end. */
int32_t fake_slot_read(void *user, uint32_t offset, uint8_t *out, uint32_t len) {
    const fake_slot *s = (const fake_slot *)user;
    if (offset > s->region_bytes || len > s->region_bytes - offset) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    return fake_flash_read(s->flash, fake_slot_base(s) + offset, out, len);
}

/** Slot erase: erases the other slot one erase unit at a time. */
int32_t fake_slot_erase(void *user) {
    fake_slot *s = (fake_slot *)user;
    int32_t rc;
    for (uint32_t a = 0u; a < s->region_bytes; a += s->flash->erase_size) {
        rc = fake_flash_erase(s->flash, fake_slot_base(s) + a);
        if (rc != 0) {
            return rc;
        }
    }
    s->open = 0u;
    return TPP_UPDATES_OK;
}
