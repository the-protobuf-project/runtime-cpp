// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/boot_reset.c The bootloader of the fake boot (fake_boot_reset
 * of boot.h): it picks the image that boots, as the profile says, and checks it.
 * @ingroup updates_tests */
#include <string.h>

#include "updates/tests/fake/boot.h"

/** The other slot. */
static uint32_t other(uint32_t s) {
    return 1u - s;
}

/* The image of the running region must be the registered one: its content hashes to the
 * registered digest. */
static void check_boot(fake_boot *b) {
    const fake_image *im = &b->image[fake_boot_region(b, b->running)];
    uint8_t buf[256], d[32], ctx[TPP_UPDATES_SHA256_CTX_MAX];
    const uint32_t base = fake_boot_region(b, b->running) * b->region_bytes;
    const tpp_updates_crypto_ops *c = b->crypto;
    b->boots++;
    if (im->size == 0u || c->sha256_start(c->user, ctx) != 0) {
        b->bad_boots++;
        return;
    }
    for (uint32_t off = 0u; off < im->size; off += sizeof buf) {
        const uint32_t n =
            im->size - off < sizeof buf ? im->size - off : (uint32_t)sizeof buf;
        fake_flash_read(b->flash, base + off, buf, n);
        c->sha256_update(c->user, ctx, buf, n);
    }
    c->sha256_finish(c->user, ctx, d);
    if (memcmp(d, im->digest, 32) != 0) {
        b->bad_boots++;
    }
}

/** Runs the fake bootloader: picks the image that boots, as the profile says, and checks
 * it. */
void fake_boot_reset(fake_boot *b, uint32_t reason) {
    const uint32_t run = b->running, oth = other(run);
    b->reset_reason = reason;
    if (b->stuck_trial && b->unconfirmed) {
        check_boot(b);
        return;
    }
    if (b->profile == FAKE_BOOT_ESP) {
        if (b->ota[run] == FAKE_OTA_ABORTED ||
            b->unconfirmed) { /* a rollback was asked for, or a reset in the trial */
            b->ota[run] = FAKE_OTA_ABORTED;
            b->running = oth;
            b->unconfirmed = 0u;
        } else if (b->ota[oth] == FAKE_OTA_NEW) {
            b->running = oth;
            b->ota[oth] = FAKE_OTA_PENDING;
            b->unconfirmed = 1u;
        }
    } else if (b->profile == FAKE_BOOT_MCUBOOT && (b->unconfirmed || b->pending)) {
        const uint32_t t = b->phys[0];
        b->phys[0] = b->phys[1]; /* the swap, or its undo: the images change places and
                                    the primary slot runs */
        b->phys[1] = t;
        b->unconfirmed = b->pending;
        b->pending = 0u;
    }
    check_boot(b);
}
