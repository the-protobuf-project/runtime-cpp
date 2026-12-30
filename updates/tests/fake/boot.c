// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/boot.c The fake boot; see boot.h. @ingroup updates_tests */
#include "updates/tests/fake/boot.h"

#include <string.h>

/** The other slot. */
static uint32_t other(uint32_t s) {
    return 1u - s;
}

/** The region that the logical slot is. */
uint32_t fake_boot_region(const fake_boot *b, uint32_t logical_slot) {
    return b->phys[logical_slot];
}

/** Boot info: the running and the target slot, the trial state and the version of the running image, as the profile of the fake says. */
static int32_t info(void *user, tpp_updates_boot_info *out) {
    const fake_boot *b = (const fake_boot *)user;
    const uint32_t run = fake_boot_region(b, b->running), tgt = fake_boot_region(b, other(b->running));
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out;
    out->abi_version = TPP_UPDATES_ABI_VERSION;
    out->running_slot = (uint8_t)b->running;
    out->target_slot = (uint8_t)other(b->running);
    out->confirmed = b->unconfirmed ? 0u : 1u;
    out->trial = TPP_UPDATES_TRIAL_NONE;
    if (b->profile == FAKE_BOOT_ESP) {
        if (b->unconfirmed) {
            out->trial = TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED;
        } else if (b->ota[tgt] == FAKE_OTA_NEW) {
            out->trial = TPP_UPDATES_TRIAL_PENDING;
        } else if (b->ota[tgt] == FAKE_OTA_ABORTED) {
            out->trial = TPP_UPDATES_TRIAL_REVERTED;
        }
    } else if (b->profile == FAKE_BOOT_MCUBOOT) {
        out->trial = b->unconfirmed ? TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED : b->pending ? TPP_UPDATES_TRIAL_PENDING : TPP_UPDATES_TRIAL_NONE;
    }
    memcpy(out->running_version, b->image[run].version, 8);
    out->reset_reason = (uint8_t)b->reset_reason;
    out->running_image_tag = b->no_tag ? 0u : b->image[run].tag;
    out->capabilities = b->profile == FAKE_BOOT_NOTRIAL ? 0u : TPP_UPDATES_CAP_TRIAL | TPP_UPDATES_CAP_ROLLBACK;
    return TPP_UPDATES_OK;
}

/* One numbered operation that changes what boots: 0 to run it, else the result to return (the power is off). */
static int32_t begin_op(fake_boot *b) {
    return fake_cut_op(b->cut, FAKE_OP_BOOT) == FAKE_RUN ? TPP_UPDATES_OK : TPP_UPDATES_E_IO;
}

/** Boot mark trial: the other slot boots next as a trial; Unsupported for the profile without trial. */
static int32_t mark_trial(void *user, uint8_t slot) {
    fake_boot *b = (fake_boot *)user;
    int32_t rc;
    if (b->profile == FAKE_BOOT_NOTRIAL) {
        return TPP_UPDATES_E_UNSUPPORTED;
    }
    if (b->unconfirmed) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (slot != other(b->running)) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (b->reject_mark) {
        return TPP_UPDATES_E_REJECTED;
    }
    if (b->lose_mark) {
        return TPP_UPDATES_OK;
    }
    rc = begin_op(b);
    if (rc != 0) {
        return rc;
    }
    if (b->profile == FAKE_BOOT_ESP) {
        b->ota[fake_boot_region(b, slot)] = FAKE_OTA_NEW;
    } else {
        b->pending = 1u;
    }
    return b->fail_mark_after ? TPP_UPDATES_E_IO : fake_cut_end(b->cut, TPP_UPDATES_OK);
}

/** Boot confirm: keeps the running image; safe to call twice. */
static int32_t confirm(void *user) {
    fake_boot *b = (fake_boot *)user;
    int32_t rc;
    if (!b->unconfirmed) {
        return TPP_UPDATES_OK; /* safe to call twice */
    }
    rc = begin_op(b);
    if (rc != 0) {
        return rc;
    }
    b->unconfirmed = 0u;
    if (b->profile == FAKE_BOOT_ESP) {
        b->ota[fake_boot_region(b, b->running)] = FAKE_OTA_VALID;
    }
    return fake_cut_end(b->cut, TPP_UPDATES_OK);
}

/** Boot rollback: the ESP profile marks the image invalid; MCUboot (and a platform without trial) has nothing to do. */
static int32_t request_rollback(void *user) {
    fake_boot *b = (fake_boot *)user;
    int32_t rc;
    if (b->profile != FAKE_BOOT_ESP) {
        return TPP_UPDATES_OK; /* MCUboot reverts by itself at the next reset; a platform without trial has nothing to undo */
    }
    rc = begin_op(b);
    if (rc != 0) {
        return rc;
    }
    b->ota[fake_boot_region(b, b->running)] = FAKE_OTA_ABORTED;
    return fake_cut_end(b->cut, TPP_UPDATES_OK);
}

/** Boot cancel: takes the pending trial back. */
static int32_t cancel_trial(void *user) {
    fake_boot *b = (fake_boot *)user;
    const uint32_t tgt = fake_boot_region(b, other(b->running));
    int32_t rc;
    if (b->profile == FAKE_BOOT_NOTRIAL) {
        return TPP_UPDATES_E_UNSUPPORTED;
    }
    if (b->profile == FAKE_BOOT_ESP ? b->ota[tgt] != FAKE_OTA_NEW : !b->pending) {
        return TPP_UPDATES_OK; /* nothing is pending */
    }
    rc = begin_op(b);
    if (rc != 0) {
        return rc;
    }
    if (b->profile == FAKE_BOOT_ESP) {
        b->ota[tgt] = FAKE_OTA_UNDEFINED;
    } else {
        b->pending = 0u;
    }
    return fake_cut_end(b->cut, TPP_UPDATES_OK);
}

/** Boot reboot: counts it and starts the fake device again, as the boot loader would; Io while the power is cut. */
static int32_t reboot(void *user) {
    fake_boot *b = (fake_boot *)user;
    if (b->cut->dead || b->no_reboot) {
        return TPP_UPDATES_E_IO;
    }
    b->reboots++;
    b->cut->dead = 1u; /* the device is gone: nothing more happens until the test starts it again */
    return TPP_UPDATES_OK;
}

/* The image of the running region must be the registered one: its content hashes to the registered digest. */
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
        const uint32_t n = im->size - off < sizeof buf ? im->size - off : (uint32_t)sizeof buf;
        fake_flash_read(b->flash, base + off, buf, n);
        c->sha256_update(c->user, ctx, buf, n);
    }
    c->sha256_finish(c->user, ctx, d);
    if (memcmp(d, im->digest, 32) != 0) {
        b->bad_boots++;
    }
}

/** Runs the fake bootloader: picks the image that boots, as the profile says, and checks it. */
void fake_boot_reset(fake_boot *b, uint32_t reason) {
    const uint32_t run = b->running, oth = other(run);
    b->reset_reason = reason;
    if (b->stuck_trial && b->unconfirmed) {
        check_boot(b);
        return;
    }
    if (b->profile == FAKE_BOOT_ESP) {
        if (b->ota[run] == FAKE_OTA_ABORTED || b->unconfirmed) { /* a rollback was asked for, or a reset in the trial */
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
        b->phys[0] = b->phys[1]; /* the swap, or its undo: the images change places and the primary slot runs */
        b->phys[1] = t;
        b->unconfirmed = b->pending;
        b->pending = 0u;
    }
    check_boot(b);
}

/** Makes the boot of a profile over the flash, with slot 0 running and confirmed; 0, or -1. */
int fake_boot_init(fake_boot *b, uint32_t profile, fake_flash *flash, uint32_t region_bytes, fake_cut *cut, const tpp_updates_crypto_ops *crypto) {
    memset(b, 0, sizeof *b);
    b->profile = profile;
    b->phys[1] = 1u;
    b->ota[0] = FAKE_OTA_VALID;
    b->flash = flash;
    b->region_bytes = region_bytes;
    b->cut = cut;
    b->crypto = crypto;
    b->ops.struct_size = (uint32_t)sizeof b->ops;
    b->ops.abi_version = TPP_UPDATES_ABI_VERSION;
    b->ops.user = b;
    b->ops.info = info;
    b->ops.mark_trial = mark_trial;
    b->ops.confirm = confirm;
    b->ops.request_rollback = request_rollback;
    b->ops.cancel_trial = cancel_trial;
    b->ops.reboot = reboot;
    return region_bytes * 2u <= flash->size ? 0 : -1;
}
