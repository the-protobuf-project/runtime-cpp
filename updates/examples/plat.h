// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/examples/plat.h The fake platform of the example programs: the fakes of the tests (flash, store, boot, slot, crypto) with their state in a file, so that the device program can be stopped and started again
   and find its flash, its journal and its bootloader as it left them. The file is kept as the device goes: the flash is a mapping of it and the state of the bootloader is committed after
   each call that changes it, so a program killed with SIGKILL at any moment leaves what a power cut at that moment would (the RAM of the core, the slot and the fakes is lost). It survives the
   death of the process, not that of the computer. A fake: no real flash, no real bootloader, nothing is flashed. Test-only, like the fakes it holds. @ingroup updates_examples */
#ifndef TPP_UPDATES_EXAMPLES_PLAT_H_
#define TPP_UPDATES_EXAMPLES_PLAT_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/updates/journal.h"
#include "tpp/updates/manifest.h"
#include "updates/tests/fake/dev.h"

/** The size of the image that runs the first time, in bytes. */
#define PLAT_OLD_SIZE 3000u
/** The erase unit of the fake flash, in bytes. */
#define PLAT_ERASE 4096u
/** The exit code of a device program that asked for a restart: start it again with the same state file. */
#define PLAT_EXIT_RESTART 75

/** The fake platform. */
typedef struct plat {
    fake_dev d;                                                                                 /**< the fake device */
    uint32_t region_bytes, profile;                                                             /**< the slot size and the boot profile (a fake_profile) */
    uint32_t next_reason;                                                                       /**< the reason of the next start (a tpp_updates_reset) */
    uint8_t old_img[PLAT_OLD_SIZE];                                                             /**< the image that runs on the first start */
    void (*note)(void *user, uint32_t attempt, uint32_t state, uint32_t offset, uint32_t size); /**< NULL, or told of each record that the core writes */
    void *note_user;                                                                            /**< passed to note */
    uint8_t *map;     /**< the mapped state file (the flash of the fake device lives in it); NULL when closed */
    size_t map_bytes; /**< its size */
} plat;

/** Opens the platform: the state in path when the file holds one (a start with the reason that the last stop left; after a kill it is POWER_ON), else a new device with the old image running. -1 for a file that is no state of this program, of another size or another profile. 0, or -1. */
int plat_open(plat *p, const char *path, uint32_t region_bytes, uint32_t profile);
/** The state is in the file already; this commits the reason of the next start (for a stop that the core asked for it is SOFTWARE, else POWER_ON) and syncs the file. 0, or -1. */
int plat_save(plat *p);
/** Frees the flash. */
void plat_close(plat *p);
/** The version of an image as the fake bootloader writes it: major.minor.revision.build into 8 bytes. */
void plat_version_bytes(const tpp_updates_version *v, uint8_t out[8]);

#endif /* TPP_UPDATES_EXAMPLES_PLAT_H_ */
