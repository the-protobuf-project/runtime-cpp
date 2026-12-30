// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/flash.h The fake flash, strict because the safety of the
   design rests on it (docs/updates/tests.md section 1). An erase unit is erased as a
   whole (an erase that is cut leaves half of the unit cleared and the rest random). A
   program may only clear bits. A byte is programmed once between erases (a second program
   of the same byte is an error). A program is aligned to write_unit and a multiple of it.
   A read of erased flash gives 0xFF. Every rule that is broken is counted in violations
   and the call fails without effect. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_FLASH_H_
#define TPP_UPDATES_TESTS_FAKE_FLASH_H_

#include <stdint.h>

#include "updates/tests/fake/cut.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A fake flash of size bytes in erase units of erase_size and program units of
 * write_unit. */
typedef struct fake_flash {
    uint8_t *mem; /**< the content, 0xFF when erased */
    /// 1 for a byte that was programmed (or left random by a torn erase) since its last
    /// erase
    uint8_t *dirty;
    uint32_t size;       /**< bytes */
    uint32_t erase_size; /**< bytes of an erase unit */
    uint32_t write_unit; /**< bytes of a program unit */
    uint32_t violations; /**< calls that broke a rule of the flash */
    uint32_t erases;     /**< erases that ran (also torn ones) */
    uint32_t programs;   /**< programs that ran (also torn ones) */
    uint32_t rng;        /**< the generator of the random bytes of a torn erase */
    /// the controller of the power cut, shared with the other fakes
    fake_cut *cut;
} fake_flash;

/** Makes a fake flash (allocates; tests only), erased. 0, or -1. */
int fake_flash_init(fake_flash *f, uint32_t size, uint32_t erase_size,
                    uint32_t write_unit, fake_cut *cut);
/** Frees it. */
void fake_flash_free(fake_flash *f);
/** Erases the unit at addr (a multiple of erase_size). OK; INVALID_ARGUMENT for a rule
 * broken; IO when the power is off or goes with this call. */
int32_t fake_flash_erase(fake_flash *f, uint32_t addr);
/** Programs len bytes at addr (multiples of write_unit): only clearing bits, each byte
 * once. Same results as erase. */
int32_t fake_flash_program(fake_flash *f, uint32_t addr, const uint8_t *data,
                           uint32_t len);
/** Reads len bytes at addr. OK, or INVALID_ARGUMENT outside the flash. Works while the
 * power is off (the test looks at it). */
int32_t fake_flash_read(const fake_flash *f, uint32_t addr, uint8_t *out, uint32_t len);
/** 1 when every byte of [addr, addr + len) is 0xFF. */
int fake_flash_blank(const fake_flash *f, uint32_t addr, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_FLASH_H_ */
