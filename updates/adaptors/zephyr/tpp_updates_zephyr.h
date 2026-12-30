// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/adaptors/zephyr/tpp_updates_zephyr.h
 * The platform of the updates capability on Zephyr with MCUboot: the boot, slot, store and clock tables of the core over mcuboot.h, flash_img.h, flash_map.h and NVS, and
 * the incremental SHA-256 over PSA Crypto. NOT RUN: this code never ran on a board or in QEMU. It was written from the headers of the Zephyr tree on the machine that wrote
 * it (include/zephyr/dfu/mcuboot.h, dfu/flash_img.h, storage/flash_map.h, fs/nvs.h, drivers/hwinfo.h); MCUboot itself is not on that machine, so what it does at boot is from
 * the comments of those headers. README.md has the table of the call behind each function and says what a syntax check covered.
 *
 * Needs CONFIG_BOOTLOADER_MCUBOOT, CONFIG_IMG_MANAGER, CONFIG_STREAM_FLASH_ERASE (the stream erases ahead of each write, so that begin does not hold Link's timers),
 * CONFIG_NVS and CONFIG_HWINFO. A trial boot needs MCUboot built in swap mode or in direct-XIP mode with revert, which the application cannot read: build with
 * TPP_UPDATES_ZEPHYR_TRIAL=1 only when that is known (the default 0 reports no trial boot, so the device refuses every offer). This adaptor has no resume: its slot
 * says so, and every restart of an upload begins at 0 (flash_img has no offset). It does not run beside the SMP image upload of mcumgr (one slot, two writers).
 *
 * The signature check is the application's: fill verify, equal and sig_algs of the crypto table yourself, and call tpp_updates_zephyr_sha256 for the SHA-256 members. No key is
 * created or stored here, and no test key may be in a product's key table (keys.h, check_keys.sh).
 * @ingroup updates_adaptors */
#ifndef TPP_UPDATES_ZEPHYR_H_
#define TPP_UPDATES_ZEPHYR_H_

#include <stdint.h>

#include <zephyr/dfu/flash_img.h>
#include <zephyr/kvss/nvs.h>
#include <zephyr/storage/flash_map.h>

#include "tpp/updates/app.h"
#include "tpp/updates/crypto.h"
#include "tpp/updates/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The state of the adaptor, in the caller's storage; it must outlive the tables that point to it. One per device. About CONFIG_IMG_BLOCK_BUF_SIZE bytes (512 by default) and a little more. */
typedef struct tpp_updates_zephyr {
    struct flash_img_context img;  /**< the buffered writer of flash_img.h */
    struct nvs_fs *fs;             /**< the NVS file system of the journal, the history and the manifest: mounted by the application */
    const struct flash_area *area; /**< the target slot, opened for reads */
    uint32_t written;              /**< bytes of the image given to flash_img_buffered_write since begin */
    uint32_t newest[2];            /**< the sequence number of the newest cell of the journal and of the history, 0 when empty */
    uint8_t running_slot;          /**< 0 or 1: boot_fetch_active_slot at open */
    uint8_t reset_reason;          /**< a tpp_updates_reset, read once at open because hwinfo_clear_reset_cause follows */
    uint8_t open;                  /**< 1 while a write began and was not finished */
    uint8_t scanned[2];            /**< 1 once newest[] was read from NVS */
} tpp_updates_zephyr;

/** Opens the adaptor over a mounted NVS file system: reads the active slot and the reset cause (and clears it), and opens the target slot. @param z the adaptor @param fs the mounted NVS file system @return OK, NOT_FOUND (no second slot) or IO */
int32_t tpp_updates_zephyr_open(tpp_updates_zephyr *z, struct nvs_fs *fs);
/** Fills the boot table over z. @param z the adaptor @param out the table */
void tpp_updates_zephyr_boot(tpp_updates_zephyr *z, tpp_updates_boot_ops *out);
/** Fills the slot table over z (flash_img_init_id, flash_img_buffered_write, flash_area_read); the slot cannot resume. @param z the adaptor @param out the table */
void tpp_updates_zephyr_slot(tpp_updates_zephyr *z, tpp_updates_slot_ops *out);
/** Fills the store table over z: rings of cells in NVS entries, one entry for the manifest. @param z the adaptor @param out the table */
void tpp_updates_zephyr_store(tpp_updates_zephyr *z, tpp_updates_store_ops *out);
/** Fills the clock table: k_uptime_get. @param out the table */
void tpp_updates_zephyr_clock(tpp_updates_clock_ops *out);
/** Sets the SHA-256 members of out over PSA Crypto; verify, equal and sig_algs stay the application's. psa_crypto_init is the application's. @param out the crypto table */
void tpp_updates_zephyr_sha256(tpp_updates_crypto_ops *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_ZEPHYR_H_ */
