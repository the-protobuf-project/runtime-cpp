// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/dev.h One fake device: the power cut, the flash of the two slots and the flash of the store, the fake store, boot and slot over them, the test crypto, the clock and the hooks that the
   test controls. The persistent state is the flash and the boot's (the bootloader's); fake_dev_restart throws the RAM state of the fakes away, as a restart does. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_DEV_H_
#define TPP_UPDATES_TESTS_FAKE_DEV_H_

#include <stdint.h>

#include "tpp/updates/app.h"
#include "updates/tests/crypto/openssl_crypto.h"
#include "updates/tests/fake/slot.h"
#include "updates/tests/fake/store.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The key_id of the RFC 8032 section 7.1 TEST 1 key in the key table of a fake device (a test key id: from 4294967280 up). */
#define FAKE_KEY_ID 4294967280u
/** A reason for fake_dev_restart that is no reset: the core and the fakes lose their RAM and the bootloader does not run (the program restarts itself, states.md section 4 rows 2, 8 and 14). */
#define FAKE_RESTART_CORE_ONLY 0xFFu
/** The most records that the hooks remember. */
#define FAKE_MAX_RECORDS 128u

/** What the hooks of the fake device say and what they were asked. */
typedef struct fake_hooks {
    uint32_t gate;                        /**< the answer of precheck (a tpp_updates_gate) */
    uint32_t retry_after_s;               /**< the retry_after_s that it sets */
    uint32_t health;                      /**< the answer of health (a tpp_updates_health) */
    uint32_t awake;                       /**< keep_awake is on now */
    uint32_t awake_on, before_reboot;     /**< calls of keep_awake(1); calls of before_reboot */
    uint32_t prechecks, healths;          /**< calls of precheck and of health */
    uint32_t n_records;                   /**< records seen by on_record (the first FAKE_MAX_RECORDS are kept) */
    uint8_t record[FAKE_MAX_RECORDS][96]; /**< those records */
} fake_hooks;

/** The fake device. */
typedef struct fake_dev {
    fake_cut cut;                          /**< the power cut, numbering every durable operation of the fakes */
    fake_flash slots;                      /**< the flash of the two slots, region r at r * region_bytes */
    fake_flash store_flash;                /**< the flash of the store */
    fake_store store;                      /**< the journal, the history and the blob */
    fake_boot boot;                        /**< the bootloader */
    fake_slot slot;                        /**< the target slot */
    tpp_test_keys keys;                    /**< the public keys of the crypto table */
    tpp_updates_crypto_ops crypto;         /**< SHA-256 and Ed25519 over OpenSSL */
    uint64_t now_ms;                       /**< the clock; the test moves it */
    tpp_updates_clock_ops clock;           /**< the table to give the core */
    fake_hooks h;                          /**< what the hooks say and saw */
    tpp_updates_hooks hooks;               /**< the table to give the core */
    uint32_t region_bytes;                 /**< bytes of a slot */
    uint32_t journal_units, history_units; /**< units of the rings of the store */
} fake_dev;

/** Makes a device of a boot profile with slots of region_bytes and erase units of erase_size, the old image running (installed at region 0 by the caller before fake_dev_start). 0, or -1. */
int fake_dev_init(fake_dev *d, uint32_t profile, uint32_t region_bytes, uint32_t erase_size, uint32_t journal_units, uint32_t history_units);
/** Frees the flash. */
void fake_dev_free(fake_dev *d);
/** Puts an image into a region of flash (as if it had been flashed: its bytes count as programmed) and registers it as what that region must hold when it boots. */
void fake_dev_install(fake_dev *d, uint32_t region, const uint8_t *img, uint32_t size, const uint8_t version[8]);
/** Registers what the target region must hold when it boots, without writing it. */
void fake_dev_expect(fake_dev *d, uint32_t region, const uint8_t *img, uint32_t size, const uint8_t version[8]);
/** The first boot: the bootloader runs with reason POWER_ON. */
void fake_dev_start(fake_dev *d);
/** A restart: power or a restart that the core asked for. The power is on, the RAM of the fakes is gone, the bootloader runs with reason. */
void fake_dev_restart(fake_dev *d, uint32_t reason);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_DEV_H_ */
