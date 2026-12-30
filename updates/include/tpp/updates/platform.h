// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/platform.h
 * The platform interfaces of the updates capability: boot (which image runs, how to try one, how to keep it), slot (the area that receives the new image) and store (the
 * journal, the history and the manifest), as C function tables in the style of Link's ports (docs/updates/platform.md). The application or an adaptor fills a table and
 * it must outlive the core. Rules for every port: called only from the core's own entry points, one at a time; a port never calls back into the core and never calls
 * Link; results are the numbers of codes.h and never a vendor code.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_PLATFORM_H_
#define TPP_UPDATES_PLATFORM_H_

#include <stdint.h>

#include "tpp/updates/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The state of a trial boot as the platform knows it. */
typedef enum tpp_updates_trial {
    TPP_UPDATES_TRIAL_NONE = 0,                /**< no switch is pending and the running image is not on trial */
    TPP_UPDATES_TRIAL_PENDING = 1,             /**< mark_trial was done; the next boot takes the target slot once */
    TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED = 2, /**< the running image is a first boot on trial; a reset reverts */
    TPP_UPDATES_TRIAL_REVERTED = 3             /**< the last trial failed and the old image runs again (platforms that can tell) */
} tpp_updates_trial;

/** Why the last boot happened. Values never change. */
typedef enum tpp_updates_reset {
    TPP_UPDATES_RESET_UNKNOWN = 0,    /**< the platform cannot tell */
    TPP_UPDATES_RESET_POWER_ON = 1,   /**< power came back after it was off */
    TPP_UPDATES_RESET_SOFTWARE = 2,   /**< the program asked for a restart */
    TPP_UPDATES_RESET_WATCHDOG = 3,   /**< a watchdog of any kind */
    TPP_UPDATES_RESET_BROWNOUT = 4,   /**< the supply fell too low */
    TPP_UPDATES_RESET_PANIC = 5,      /**< an exception or a fault */
    TPP_UPDATES_RESET_DEEP_SLEEP = 6, /**< the device woke from a deep sleep that lost the RAM */
    TPP_UPDATES_RESET_EXTERNAL = 7    /**< a pin, a debugger or another outside source */
} tpp_updates_reset;

/** Bit of the capabilities of the boot interface: the platform can boot a slot once on trial. */
#define TPP_UPDATES_CAP_TRIAL 1u
/** Bit of the capabilities of the boot interface: the platform rolls back by itself in a trial. */
#define TPP_UPDATES_CAP_ROLLBACK 2u

/** What the boot interface reports. The caller sets struct_size and abi_version. */
typedef struct tpp_updates_boot_info {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    uint8_t running_slot;                                                                                /**< index of the slot that runs now */
    uint8_t target_slot;        /**< index of the slot that an update writes (never the running one) */
    uint8_t trial;              /**< a tpp_updates_trial */
    uint8_t confirmed;          /**< 1 when the running image is confirmed, 0 on a first boot on trial */
    uint8_t running_version[8]; /**< the running version: major u8, minor u8, revision u16, build u32, little endian */
    uint8_t reset_reason;       /**< a tpp_updates_reset: why this boot happened */
    uint8_t reserved[3];        /**< zero */
    uint32_t running_image_tag; /**< the first 4 bytes of the platform's own identity of the running image (see slot image_tag), 0 when it has none */
    uint32_t capabilities;      /**< TPP_UPDATES_CAP_TRIAL, TPP_UPDATES_CAP_ROLLBACK; the others zero */
} tpp_updates_boot_info;

/** The boot interface: which slot runs, trying a slot once, confirming, rolling back. */
typedef struct tpp_updates_boot_ops {
    /** @{ */ uint32_t struct_size, abi_version; /**< the adaptor's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    void *user;                                                                                           /**< passed to every function */
    /** Fills out. Never changes anything. UNSUPPORTED when the platform has no second slot. */
    int32_t (*info)(void *user, tpp_updates_boot_info *out);
    /** Makes the target slot boot once, on trial: the next boot runs it, and a reset before confirm returns to the old image. May block. BAD_STATE when the running image is itself on trial; UNSUPPORTED without trial boot; REJECTED when the platform's check of the slot fails. Does not restart. */
    int32_t (*mark_trial)(void *user, uint8_t slot);
    /** Makes the running image permanent. Safe to call twice. May block. */
    int32_t (*confirm)(void *user);
    /** Marks the running image unfit and the other slot the one to boot, without restarting. May block. On a platform whose bootloader reverts by itself at the next reset (MCUboot) it does nothing and returns OK. */
    int32_t (*request_rollback)(void *user);
    /** Forgets a pending trial, so that the next boot runs the old image; a no-op when nothing is pending. Used when a mark_trial failed or did not take. May block. UNSUPPORTED when the platform cannot. */
    int32_t (*cancel_trial)(void *user);
    /** Restarts the device now. Does not return when it works; returns an error when the platform cannot restart. */
    int32_t (*reboot)(void *user);
} tpp_updates_boot_ops;

/** Bit of the capabilities of the slot interface: begin continues at resume_at. Clear: the core writes no checkpoint and every restart begins at 0 (journal.md section 3). */
#define TPP_UPDATES_SLOT_CAP_RESUME 1u

/** The geometry of the slot that receives the image. */
typedef struct tpp_updates_slot_info {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    uint32_t capacity;   /**< the most bytes an image may have: the slot size without the platform's trailer */
    uint32_t erase_size; /**< bytes of the smallest erase unit; a multiple of 16 */
    uint32_t write_unit; /**< bytes of the smallest program unit that sync can make durable; at least 16 */
    uint8_t slot;        /**< index of this slot, the target_slot of the boot interface */
    uint8_t reserved[3]; /**< zero */
    /// TPP_UPDATES_SLOT_CAP_RESUME; the others zero. The core zeroes the struct before the call, so an adaptor that does not set it says "cannot resume"
    uint32_t capabilities;
} tpp_updates_slot_info;

/** The slot that receives the new image. Writes are sequential: each starts where the last ended. */
typedef struct tpp_updates_slot_ops {
    /** @{ */ uint32_t struct_size, abi_version; /**< the adaptor's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    void *user;                                                                                           /**< passed to every function */
    /** Fills out. Never changes anything. */
    int32_t (*info)(void *user, tpp_updates_slot_info *out);
    /** Prepares to receive size bytes, continuing at resume_at (0, or a multiple of erase_size not above size). Everything from resume_at on is erased before it is written, and an adaptor SHOULD erase as the writes reach each unit so that begin does not hold the loop for seconds, so that no byte is programmed twice without an erase; bytes below resume_at are kept. NO_SPACE when size is above capacity; BAD_STATE when the slot is the running one or a begin is open. May block. */
    int32_t (*begin)(void *user, uint32_t size, uint32_t resume_at);
    /** Writes len bytes at offset, which equals the end of the last write (INVALID_ARGUMENT otherwise). len is a multiple of 16 except for the write that ends the image. May block. */
    int32_t (*write)(void *user, uint32_t offset, const uint8_t *data, uint32_t len);
    /** Makes durable what can be made durable without padding, and sets *durable to the number of bytes at the start of the slot that are stable on flash (at most the bytes written; it may stay behind by a partial unit that the platform buffers). Never pads. May block. */
    int32_t (*sync)(void *user, uint32_t *durable);
    /** After finish, sets *tag to the first 4 bytes of the platform's own identity of the image in the slot (a hash the platform already keeps), or 0 when it has none. It names the image in the restore table of states.md; it is not security. */
    int32_t (*image_tag)(void *user, uint32_t *tag);
    /** Reads len bytes at offset from the slot, also the bytes of an earlier boot. The read-back of the digest uses it. CORRUPT on a read error. */
    int32_t (*read)(void *user, uint32_t offset, uint8_t *out, uint32_t len);
    /** Ends the writing: flushes the partial unit (padding with the erased value) and runs the platform's own check of the image. REJECTED when the platform refuses it. May block. */
    int32_t (*finish)(void *user);
    /** Discards the content of the whole slot. Called only when the application asks. May block for seconds. */
    int32_t (*erase)(void *user);
} tpp_updates_slot_ops;

/** Which ring of records. */
typedef enum tpp_updates_log {
    TPP_UPDATES_LOG_JOURNAL = 0, /**< the records of the attempt that is active, or the last one */
    TPP_UPDATES_LOG_HISTORY = 1  /**< one record for each attempt that ended */
} tpp_updates_log;

/** Bytes of the manifest blob: the attempt_id (4), the SignedManifest of 176 bytes, a CRC-32 (4). The core owns its format. */
#define TPP_UPDATES_BLOB_BYTES 184u

/** The journal, the history and the manifest of the active attempt. The store keeps cells of 96 bytes that it knows nothing about; the core owns the format and the CRC. */
typedef struct tpp_updates_store_ops {
    /** @{ */ uint32_t struct_size, abi_version; /**< the adaptor's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    void *user;                                                                                           /**< passed to every function */
    /** Appends one cell of 96 bytes after the newest. The oldest cell may be overwritten when the ring is full; the newest cell survives a power cut inside this call. May block. NO_SPACE only when the store has no usable unit. */
    int32_t (*log_append)(void *user, uint32_t log, const uint8_t cell[96]);
    /** Reads the cell that is index places behind the newest (0 is the newest) as it was last written, whole or torn; the core checks the CRC. NOT_FOUND past the oldest. */
    int32_t (*log_read)(void *user, uint32_t log, uint32_t index, uint8_t cell[96]);
    /** Replaces the manifest blob (TPP_UPDATES_BLOB_BYTES bytes). A cut inside leaves no blob or one that fails its CRC, which is acceptable because only an ended attempt can be overwritten. May block. */
    int32_t (*blob_write)(void *user, const uint8_t *blob, uint32_t len);
    /** Reads the blob into out (cap bytes) and sets *len; NOT_FOUND when there is none. */
    int32_t (*blob_read)(void *user, uint8_t *out, uint32_t cap, uint32_t *len);
} tpp_updates_store_ops;

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_PLATFORM_H_ */
