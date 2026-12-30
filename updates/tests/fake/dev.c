// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/dev.c The fake device; see dev.h. @ingroup updates_tests */
#include "updates/tests/fake/dev.h"

#include <string.h>

/** Device hook precheck: counts the call and answers what the test set (a refusal and its
 * retry time). */
static int32_t precheck(void *user, uint32_t *retry_after_s) {
    fake_hooks *h = (fake_hooks *)user;
    h->prechecks++;
    *retry_after_s = h->retry_after_s;
    return (int32_t)h->gate;
}

/** Device hook health: counts the call and answers the health the test set. */
static int32_t health(void *user) {
    fake_hooks *h = (fake_hooks *)user;
    h->healths++;
    return (int32_t)h->health;
}

/** Device hook keep awake: keeps whether the device must stay awake, and counts each time
 * it was asked to. */
static void keep_awake(void *user, int on) {
    fake_hooks *h = (fake_hooks *)user;
    h->awake = on != 0;
    if (on != 0) {
        h->awake_on++;
    }
}

/** Device hook before reboot: counts the call. */
static void before_reboot(void *user) {
    ((fake_hooks *)user)->before_reboot++;
}

/** Device hook record: keeps a copy of each record, up to FAKE_MAX_RECORDS, and counts
 * them all. */
static void on_record(void *user, const uint8_t record[96]) {
    fake_hooks *h = (fake_hooks *)user;
    if (h->n_records < FAKE_MAX_RECORDS) {
        memcpy(h->record[h->n_records], record, 96);
    }
    h->n_records++;
}

/** Clock: the test's own milliseconds. */
static uint64_t now_ms(void *user) {
    return ((fake_dev *)user)->now_ms;
}

/** Makes the fake device of a boot profile: flash, cut, boot, slot, store, crypto and
 * clock; 0, or -1. */
int fake_dev_init(fake_dev *d, uint32_t profile, uint32_t region_bytes,
                  uint32_t erase_size, uint32_t journal_units, uint32_t history_units) {
    /* The public key of RFC 8032 section 7.1 TEST 1 (a published test key) and the second
     * test key of the vector files. */
    static const uint8_t kPub1[32] = {0xD7, 0x5A, 0x98, 0x01, 0x82, 0xB1, 0x0A, 0xB7,
                                      0xD5, 0x4B, 0xFE, 0xD3, 0xC9, 0x64, 0x07, 0x3A,
                                      0x0E, 0xE1, 0x72, 0xF3, 0xDA, 0xA6, 0x23, 0x25,
                                      0xAF, 0x02, 0x1A, 0x68, 0xF7, 0x07, 0x51, 0x1A};
    memset(d, 0, sizeof *d);
    d->region_bytes = region_bytes;
    d->journal_units = journal_units;
    d->history_units = history_units;
    tpp_test_keys_add(&d->keys, FAKE_KEY_ID, TPP_UPDATES_SIG_ED25519, kPub1);
    tpp_test_crypto(&d->crypto, &d->keys);
    fake_cut_arm(&d->cut, 0u, FAKE_CUT_NONE, 0u);
    if (fake_flash_init(&d->slots, 2u * region_bytes, erase_size, 16u, &d->cut) != 0) {
        return -1;
    }
    if (fake_flash_init(&d->store_flash,
                        (journal_units + history_units + 1u) * erase_size, erase_size,
                        16u, &d->cut) != 0) {
        return -1;
    }
    if (fake_store_init(&d->store, &d->store_flash, 0u, journal_units, history_units) !=
        0) {
        return -1;
    }
    if (fake_boot_init(&d->boot, profile, &d->slots, region_bytes, &d->cut, &d->crypto) !=
            0 ||
        fake_slot_init(&d->slot, &d->boot) != 0) {
        return -1;
    }
    d->clock = (tpp_updates_clock_ops){(uint32_t)sizeof d->clock, TPP_UPDATES_ABI_VERSION,
                                       d, now_ms};
    d->hooks = (tpp_updates_hooks){(uint32_t)sizeof d->hooks,
                                   TPP_UPDATES_ABI_VERSION,
                                   &d->h,
                                   precheck,
                                   health,
                                   keep_awake,
                                   before_reboot,
                                   on_record};
    return 0;
}

/** Frees the flash of the device. */
void fake_dev_free(fake_dev *d) {
    fake_flash_free(&d->slots);
    fake_flash_free(&d->store_flash);
}

/** Puts an image of size bytes with a version into a region of the fake flash, with its
 * digest, as a flashing tool would. */
static void set_image(fake_dev *d, uint32_t region, const uint8_t *img, uint32_t size,
                      const uint8_t version[8]) {
    fake_image *im = &d->boot.image[region];
    uint8_t ctx[TPP_UPDATES_SHA256_CTX_MAX];
    memset(im, 0, sizeof *im);
    im->size = size;
    memcpy(im->version, version, 8);
    d->crypto.sha256_start(d->crypto.user, ctx);
    d->crypto.sha256_update(d->crypto.user, ctx, img, size);
    d->crypto.sha256_finish(d->crypto.user, ctx, im->digest);
    im->tag = (uint32_t)im->digest[0] | ((uint32_t)im->digest[1] << 8) |
              ((uint32_t)im->digest[2] << 16) | ((uint32_t)im->digest[3] << 24);
}

/** Registers what a region must hold when it boots, without writing it. */
void fake_dev_expect(fake_dev *d, uint32_t region, const uint8_t *img, uint32_t size,
                     const uint8_t version[8]) {
    set_image(d, region, img, size, version);
}

/** Writes an image into a region of the flash, as programmed, and registers it. */
void fake_dev_install(fake_dev *d, uint32_t region, const uint8_t *img, uint32_t size,
                      const uint8_t version[8]) {
    const uint32_t at = region * d->region_bytes;
    memcpy(d->slots.mem + at, img, size);
    memset(d->slots.dirty + at, 1, size);
    set_image(d, region, img, size, version);
}

/** The first boot: the bootloader runs with reason POWER_ON. */
void fake_dev_start(fake_dev *d) {
    fake_boot_reset(&d->boot, TPP_UPDATES_RESET_POWER_ON);
}

/** A restart: the RAM of the fakes is gone and, but for a restart of the core only, the
 * bootloader runs with reason. */
void fake_dev_restart(fake_dev *d, uint32_t reason) {
    fake_cut_restart(&d->cut);
    fake_slot_reset(&d->slot);
    d->h.awake = 0u;
    if (reason != FAKE_RESTART_CORE_ONLY) {
        fake_boot_reset(&d->boot, reason);
    }
}
