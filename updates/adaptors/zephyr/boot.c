// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/zephyr/boot.c
 * The boot table over mcuboot.h. NOT RUN (see tpp_updates_zephyr.h). MCUboot reverts an
 * unconfirmed image by itself at the next reset (mcuboot.h), so request_rollback does
 * nothing and returns OK, and a failed trial is never REVERTED here (platform-map.md
 * section 1: the core reads NONE with the old slot running).
 * @ingroup updates_adaptors */
#include <string.h>

#include <zephyr/drivers/hwinfo.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/sys/reboot.h>

#include "zephyr_map.h"

#ifndef TPP_UPDATES_ZEPHYR_TRIAL
/** 1 when the boot table reports a trial boot: set it only when MCUboot is built in swap
 * mode or in direct-XIP mode with revert, which the application cannot read. */
#define TPP_UPDATES_ZEPHYR_TRIAL 0
#endif

/** The reset reason of the updates core for Zephyr's reset cause bits, the most telling
 * bit first. @param cause the bits of hwinfo_get_reset_cause @return a tpp_updates_reset
 */
static uint8_t reason(uint32_t cause) {
    if (cause & RESET_POR) {
        return TPP_UPDATES_RESET_POWER_ON;
    }
    if (cause & RESET_BROWNOUT) {
        return TPP_UPDATES_RESET_BROWNOUT;
    }
    if (cause & RESET_WATCHDOG) {
        return TPP_UPDATES_RESET_WATCHDOG;
    }
    if (cause & (RESET_SOFTWARE | RESET_USER)) {
        return TPP_UPDATES_RESET_SOFTWARE;
    }
    if (cause & RESET_CPU_LOCKUP) {
        return TPP_UPDATES_RESET_PANIC; /* a fault is not told from other resets
                                           (platform-map.md): lockup is the nearest */
    }
    if (cause & (RESET_PIN | RESET_DEBUG)) {
        return TPP_UPDATES_RESET_EXTERNAL;
    }
    if (cause & RESET_LOW_POWER_WAKE) {
        return TPP_UPDATES_RESET_DEEP_SLEEP;
    }
    return TPP_UPDATES_RESET_UNKNOWN;
}

int32_t tpp_updates_zephyr_open(tpp_updates_zephyr *z, struct nvs_fs *fs) {
    uint32_t cause = 0u;
    memset(z, 0, sizeof *z);
    z->fs = fs;
    z->running_slot = boot_fetch_active_slot() == 1u ? 1u : 0u;
    if (hwinfo_get_reset_cause(&cause) == 0) {
        (void)
            hwinfo_clear_reset_cause(); /* the bits stay until cleared: read once, here */
    }
    z->reset_reason = reason(cause);
    if (flash_area_open(tpp_zephyr_area_id((uint8_t)(1u - z->running_slot)), &z->area) !=
        0) {
        return TPP_UPDATES_E_NOT_FOUND;
    }
    return TPP_UPDATES_OK;
}

/** Boot info: the running and the target slot, the trial state from MCUboot, and the
 * version of the running image. @param u the adaptor (a tpp_updates_zephyr) @param o the
 * info to fill @return OK */
static int32_t b_info(void *u, tpp_updates_boot_info *o) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    struct mcuboot_img_header hdr;
    const int swap = mcuboot_swap_type();
    o->running_slot = z->running_slot, o->target_slot = (uint8_t)(1u - z->running_slot);
    o->confirmed = boot_is_img_confirmed() ? 1u : 0u;
    o->trial = o->confirmed
                   ? ((swap == BOOT_SWAP_TYPE_TEST || swap == BOOT_SWAP_TYPE_PERM)
                          ? TPP_UPDATES_TRIAL_PENDING
                          : TPP_UPDATES_TRIAL_NONE)
                   : TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED;
    memset(o->running_version, 0, sizeof o->running_version);
    o->capabilities = 0u;
    if (boot_read_bank_header(tpp_zephyr_area_id(z->running_slot), &hdr, sizeof hdr) ==
            0 &&
        hdr.mcuboot_version == 1u) {
        const struct mcuboot_img_sem_ver *v = &hdr.h.v1.sem_ver;
        o->running_version[0] = v->major, o->running_version[1] = v->minor,
        o->running_version[2] = (uint8_t)v->revision,
        o->running_version[3] = (uint8_t)(v->revision >> 8);
        for (uint32_t i = 0u; i < 4u; i++) {
            o->running_version[4u + i] = (uint8_t)(v->build_num >> (8u * i));
        }
        if (TPP_UPDATES_ZEPHYR_TRIAL) {
            o->capabilities = TPP_UPDATES_CAP_TRIAL | TPP_UPDATES_CAP_ROLLBACK;
        }
    }
    o->reset_reason = z->reset_reason;
    o->running_image_tag = 0u; /* none: see the slot's image_tag */
    return TPP_UPDATES_OK;
}

/** Boot mark: asks MCUboot to boot the other slot once as a test; BadState while the
 * running image is not confirmed. @param u the adaptor (a tpp_updates_zephyr) @param slot
 * the target slot @return OK, UNSUPPORTED, INVALID_ARGUMENT, BAD_STATE or IO */
static int32_t b_mark(void *u, uint8_t slot) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    if (!TPP_UPDATES_ZEPHYR_TRIAL) {
        return TPP_UPDATES_E_UNSUPPORTED;
    }
    if (slot != 1u - z->running_slot) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!boot_is_img_confirmed()) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    return boot_request_upgrade(BOOT_UPGRADE_TEST) == 0 ? TPP_UPDATES_OK
                                                        : TPP_UPDATES_E_IO;
}

/** Boot confirm: confirms the running image, so MCUboot keeps it. @param u the adaptor (a
 * tpp_updates_zephyr) @return OK, or IO */
static int32_t b_confirm(void *u) {
    (void)u;
    return boot_write_img_confirmed() == 0
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO; /* safe to repeat (mcuboot.h) */
}

/** Boot rollback: nothing to do, because MCUboot reverts an unconfirmed image at the next
 * reset. @param u the adaptor (a tpp_updates_zephyr) @return OK */
static int32_t b_rollback(void *u) {
    (void)u;
    return TPP_UPDATES_OK; /* MCUboot reverts an unconfirmed image at the next reset */
}

/** Boot cancel: erases the pending image, which takes its pending mark with it. @param u
 * the adaptor (a tpp_updates_zephyr) @return OK, or IO */
static int32_t b_cancel(void *u) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    /* Erasing the pending image takes its pending mark with it: reasoned from the header;
     * MCUboot's own handling was not read. */
    return boot_erase_img_bank(tpp_zephyr_area_id((uint8_t)(1u - z->running_slot))) == 0
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

/** Boot reboot: a cold restart; it never returns. @param u the adaptor (a
 * tpp_updates_zephyr) @return IO, which is never seen */
static int32_t b_reboot(void *u) {
    (void)u;
    sys_reboot(SYS_REBOOT_COLD);
    return TPP_UPDATES_E_IO; /* sys_reboot does not return */
}

void tpp_updates_zephyr_boot(tpp_updates_zephyr *z, tpp_updates_boot_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->user = z;
    out->info = b_info, out->mark_trial = b_mark, out->confirm = b_confirm,
    out->request_rollback = b_rollback, out->cancel_trial = b_cancel,
    out->reboot = b_reboot;
}
