// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/boot.h The fake boot of the updates tests, in three profiles (docs/updates/tests.md section 1): ESP-IDF's bootloader with the rollback option (a new slot is NEW, then
   PENDING_VERIFY at its boot, ABORTED at the next reset; the slot index says which image runs), MCUboot's test swap (the new image runs from the primary slot after the swap and
   reverts at the next reset unless confirmed: no slot index ever names the target), and a platform that cannot try a slot once. Its state is the bootloader's, so it survives a restart.
   It "boots" an image by checking the content of the slot against the image that the test registered for that slot: booting anything else is a failed test (bad_boots). Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_BOOT_H_
#define TPP_UPDATES_TESTS_FAKE_BOOT_H_

#include <stdint.h>

#include "tpp/updates/crypto.h"
#include "tpp/updates/platform.h"
#include "updates/tests/fake/cut.h"
#include "updates/tests/fake/flash.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The profiles. */
typedef enum fake_profile {
    FAKE_BOOT_ESP = 1,      /**< ESP-IDF with the rollback option */
    FAKE_BOOT_MCUBOOT = 2,  /**< MCUboot, test swap */
    FAKE_BOOT_NOTRIAL = 3   /**< a platform that cannot try a slot once */
} fake_profile;

/** The states of an ESP-IDF OTA slot that the fake keeps. */
typedef enum fake_ota {
    FAKE_OTA_UNDEFINED = 0, FAKE_OTA_NEW = 1, FAKE_OTA_PENDING = 2, FAKE_OTA_VALID = 3, FAKE_OTA_ABORTED = 4  /**< as esp_ota_img_states_t */
} fake_ota;

/** An image that the test says is in a region of flash: its size, digest, version and the tag of its identity. */
typedef struct fake_image {
    uint32_t size;       /**< bytes; 0 when none is registered */
    uint32_t tag;        /**< the first 4 bytes of the digest, little endian */
    uint8_t digest[32];  /**< SHA-256 of the image */
    uint8_t version[8];  /**< the version of the image, as the manifest writes it */
} fake_image;

/** The boot interface state. */
typedef struct fake_boot {
    uint32_t profile;                /**< a fake_profile */
    uint32_t running;                /**< the logical slot that runs (ESP: the region; MCUboot: always 0, the primary) */
    uint32_t phys[2];                /**< the region of each logical slot (MCUboot swaps them) */
    uint32_t ota[2];                 /**< ESP: the state of each region */
    uint32_t pending, unconfirmed;   /**< MCUboot: a test swap is asked for; the running image is on trial (both profiles) */
    uint32_t reset_reason;           /**< a tpp_updates_reset: why the last boot happened */
    uint32_t bad_boots, boots;       /**< boots of an image that is not the registered one; boots */
    uint32_t reboots;                /**< restarts that the core asked for */
    uint32_t fail_mark_after;        /**< mark_trial applies its effect and then fails with IO (the power stays on) */
    uint32_t reject_mark;            /**< mark_trial answers REJECTED without effect */
    uint32_t stuck_trial;            /**< the bootloader never reverts a trial: an unconfirmed image stays after a reset (a faulty platform; the core must not restart for ever) */
    uint32_t lose_mark;              /**< mark_trial answers OK and does nothing: the boot mark is lost (a faulty platform; the new image never runs) */
    uint32_t no_reboot;              /**< reboot answers IO and the device stays up: the platform cannot restart (a faulty platform; the core tries again every second) */
    uint32_t no_tag;                 /**< the platform has no image tag (0 everywhere) */
    fake_image image[2];             /**< what is registered for each region */
    fake_flash *flash;               /**< the slots: region r starts at r * region_bytes */
    uint32_t region_bytes;           /**< bytes of a region */
    fake_cut *cut;                   /**< the power cut: a call that changes what boots is one numbered operation */
    const tpp_updates_crypto_ops *crypto;  /**< SHA-256 for the check of a booted image */
    tpp_updates_boot_ops ops;        /**< the table to give the core; user is this struct */
} fake_boot;

/** Makes the boot of a profile over the flash; slot 0 runs, confirmed. 0, or -1. */
int fake_boot_init(fake_boot *b, uint32_t profile, fake_flash *flash, uint32_t region_bytes, fake_cut *cut, const tpp_updates_crypto_ops *crypto);
/** The bootloader runs: picks the image that boots, as the profile says, and checks it. reason is a tpp_updates_reset. */
void fake_boot_reset(fake_boot *b, uint32_t reason);
/** The region that the logical slot is: the one the fake slot writes when slot is the target. */
uint32_t fake_boot_region(const fake_boot *b, uint32_t logical_slot);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_BOOT_H_ */
