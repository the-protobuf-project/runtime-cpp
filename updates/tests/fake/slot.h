// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/fake/slot.h The fake slot over the fake flash: the target slot of the fake boot, written sequentially as the platform interface says (docs/updates/platform.md section 4). It erases a unit when the
   writes reach it (so no byte is programmed twice without an erase), buffers a partial program unit in RAM until the next write or finish, and runs the platform's check
   at finish (it refuses when reject_finish is set). Its RAM state is lost at a restart; the flash and the registered images are not. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_FAKE_SLOT_H_
#define TPP_UPDATES_TESTS_FAKE_SLOT_H_

#include <stdint.h>

#include "updates/tests/fake/boot.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The fake slot. */
typedef struct fake_slot {
    fake_boot *boot;              /**< which region is the target now */
    fake_flash *flash;            /**< the regions of the slots */
    uint32_t region_bytes;        /**< bytes of a region, which is also its capacity */
    uint32_t open;                /**< a begin is open (RAM) */
    uint32_t size, total;         /**< bytes of the image being received; bytes accepted so far, those in buf included (RAM) */
    uint32_t erased_to;           /**< the end of the part of the region that is erased or kept: the next unit is erased when the writes reach it (RAM) */
    uint32_t nbuf;                /**< bytes of a partial program unit waiting in buf (RAM) */
    uint8_t buf[16];              /**< the partial unit */
    uint32_t no_resume;           /**< the platform cannot resume: info clears the resume bit and begin refuses a resume_at above 0 (scenario 12) */
    uint32_t reject_finish;       /**< finish answers REJECTED (the platform's own check refuses the image) */
    tpp_updates_slot_ops ops;     /**< the table to give the core; user is this struct */
} fake_slot;

/** Makes the slot over the regions of boot's flash. 0. */
int fake_slot_init(fake_slot *s, fake_boot *boot);
/** The restart: the RAM state is gone (a begin is no longer open, the partial unit is lost). */
void fake_slot_reset(fake_slot *s);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_FAKE_SLOT_H_ */
