// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake/store.h The fake store over the fake flash: the journal and
   the history as rings of cells of 96 bytes, and the manifest blob
   (docs/updates/journal.md section 1, platform.md section 5). It keeps the rule by
   construction: each ring is made of erase units that start with a header (magic, a unit
   number, a CRC); a unit is erased only after the newest cell sits in another one, and
   its header is written after the erase and before its first cell, so a cut leaves the
   older units whole and the newest complete cell readable. All its state is in the flash:
   a new fake_store over the same flash after a cut sees what the flash holds. Not
   shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_STORE_H_
#define TPP_UPDATES_TESTS_FAKE_STORE_H_

#include <stdint.h>

#include "tpp/updates/platform.h"
#include "updates/tests/fake/flash.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of the header of a ring unit and of the blob. */
#define FAKE_STORE_HEADER 16u

/** The fake store: where its units are, and its table of functions. */
typedef struct fake_store {
    fake_flash *flash; /**< the flash it sits on */
    /// first byte of its area in the flash, a multiple of the erase size
    uint32_t base;
    /// units of the journal and of the history, at least 2 each
    uint32_t units[2];
    uint32_t cells_per_unit;   /**< cells of 96 bytes in one unit after the header */
    tpp_updates_store_ops ops; /**< the table to give the core; user is this struct */
} fake_store;

/** Bytes of flash that a store with these rings needs: both rings and one unit for the
 * blob. */
uint32_t fake_store_bytes(const fake_flash *flash, uint32_t journal_units,
                          uint32_t history_units);
/** Makes the store over the area at base of the flash (nothing is written: a store that
 * finds its units used goes on from them). 0, or -1 for a bad geometry. */
int fake_store_init(fake_store *s, fake_flash *flash, uint32_t base,
                    uint32_t journal_units, uint32_t history_units);
/** The most cells that a ring always keeps: one unit fewer than it has, full. */
uint32_t fake_store_keeps(const fake_store *s, uint32_t log);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_STORE_H_ */
