/* The fake platform of the example programs: the fakes of the tests (flash, store, boot, slot, crypto) with their state in a file, so that the device program can be stopped and started again
   and find its flash, its journal and its bootloader as it left them. A fake: no real flash, no real bootloader, nothing is flashed. Test-only, like the fakes it holds. */
#ifndef TPP_UPDATES_EXAMPLES_PLAT_H_
#define TPP_UPDATES_EXAMPLES_PLAT_H_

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
    fake_dev d;                          /**< the fake device */
    uint32_t region_bytes, profile;      /**< the slot size and the boot profile (a fake_profile) */
    uint32_t next_reason;                /**< the reason of the next start (a tpp_updates_reset) */
    uint8_t old_img[PLAT_OLD_SIZE];      /**< the image that runs on the first start */
    void (*note)(void *user, uint32_t attempt, uint32_t state, uint32_t offset, uint32_t size);  /**< NULL, or told of each record that the core writes */
    void *note_user;                     /**< passed to note */
} plat;

/** Opens the platform: the state in path when the file exists (a start with the reason that the last stop left), else a new device with the old image running. 0, or -1. */
int plat_open(plat *p, const char *path, uint32_t region_bytes, uint32_t profile);
/** Writes the state to path; for a stop that the core asked for the next reason is SOFTWARE, else POWER_ON. 0, or -1. */
int plat_save(plat *p, const char *path);
/** Frees the flash. */
void plat_close(plat *p);
/** The version of an image as the fake bootloader writes it: major.minor.revision.build into 8 bytes. */
void plat_version_bytes(const tpp_updates_version *v, uint8_t out[8]);

#endif /* TPP_UPDATES_EXAMPLES_PLAT_H_ */
