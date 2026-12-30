// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/internal.h Internal to the core: the state of the device and the
 * functions that its source files share. Not a public interface. @ingroup updates_core */
#ifndef TPP_UPDATES_SRC_INTERNAL_H_
#define TPP_UPDATES_SRC_INTERNAL_H_

#include <stdint.h>

#include "tpp/updates/core.h"

/** The magic of an initialised core. */
#define U_MAGIC 0x55504454u
/** The bytes of a block that the digest is read back in. */
#define U_VERIFY_BLOCK 256u
/** The default chunk and the default delay between the reply to apply and the restart. */
#define U_DEFAULT_REBOOT_MS 1000u

/** The state of the device core: caller memory, no allocation. The staging buffers, their
 * lengths and the hash context follow in the same memory. */
struct tpp_updates {
    /// the configuration as given (the pointers are the caller's)
    tpp_updates_config cfg;
    uint32_t magic;   /**< U_MAGIC */
    uint32_t started; /**< tpp_updates_start has run */
    /// the newest valid record of the journal: the attempt that is active, or the last
    /// one
    tpp_updates_record rec;
    uint32_t have_rec; /**< rec is valid */
    /** @{ */ uint32_t jseq, hseq;
    /**< seq of the newest record of the journal and of the history, 0 for none */ /** @}
                                                                                    */
    /// the security floor: the highest of the newest record of each log, raised at
    /// CONFIRMED
    uint32_t floor;
    /// bit 0 the journal, bit 1 the history is damaged: offers are refused
    uint32_t damaged;
    tpp_updates_manifest man; /**< the manifest of the active attempt */
    /// its blob as the store keeps it: attempt_id, 176 bytes, CRC
    uint8_t blob[TPP_UPDATES_BLOB_BYTES];
    uint32_t chunk; /**< the chunk size of the active attempt */
    /// bytes that the slot holds for the active attempt (the live offset)
    uint32_t live;
    /// bytes in the staging buffers, not yet written
    uint32_t staged;
    /** @{ */ uint32_t head, count;
    /**< the oldest staging buffer, and how many are in use */ /** @} */
    /// a slot begin is open for the active attempt
    uint32_t slot_open;
    /// what poll does next after the last byte: 0 nothing, 1 sync and finish, 2 verify
    uint32_t phase;
    uint32_t ckpt; /**< a checkpoint of the durable offset is due */
    /** @{ */ uint32_t vpos, vstarted;
    /**< the read-back of the digest: bytes read, and the hash is started */ /** @} */
    /// RAM only: ApplyUpdate took the cheap checks and the read-back of the slot runs in
    /// the polls (states.md section 2, row 9); a restart clears it
    uint32_t applying;
    /// the delay before the restart that the apply asked for (0: the default); valid
    /// while applying
    uint32_t apply_delay_ms;
    /** @{ */ uint64_t trial_start_ms, healthy_since_ms, next_health_ms;
    /**< the trial: its start, since when the health is OK, the next health call */ /** @}
                                                                                     */
    /** @{ */ uint32_t healthy, host_ok;
    /**< the health hook says OK now; the updater confirmed */ /** @} */
    /// when the restart after apply is due (valid when reboot_wait)
    uint64_t reboot_at_ms;
    uint32_t reboot_wait; /**< a restart is waiting for reboot_at_ms */
    uint32_t failures;    /**< failed attempts and rollbacks written since this start */
    /// repairs that the restore made (rows 13 to 15 of states.md section 4), for the
    /// tests
    uint32_t counted;
    uint8_t *stage;      /**< staging buffers: staging_count of max_chunk bytes */
    uint32_t *stage_len; /**< the length of each */
    uint8_t *ctx;        /**< the context of the SHA-256 */
};

/** Zeroes si, sets its struct_size and abi_version and calls the slot's info, so that a
 * member an adaptor does not know stays 0. @param u the core @param si the info to fill
 * @return the slot's result */
int32_t u_slot_info(const tpp_updates *u, tpp_updates_slot_info *si);
/** Reads the clock. @param u the core @return milliseconds since boot */
uint64_t u_now(const tpp_updates *u);
/** Appends the record of the active attempt with state, reason, offset and flags to the
 * journal, and to the history for an end state. @param u the core @param state the state
 * @param reason the reason @param offset the offset @param flags the flags @return OK;
 * the store's error (rec is then not changed) */
int32_t u_put(tpp_updates *u, uint32_t state, uint32_t reason, uint32_t offset,
              uint32_t flags);
/** Appends the newest record again with TPP_UPDATES_FLAG_RESTART_TRIED set, to the
 * journal only: the restart that its state asks for is being made now (states.md section
 * 4, rows 2 and 13). @param u the core @return OK, or the store's error */
int32_t u_mark_tried(tpp_updates *u);
/** Appends the record r to the history with the next history seq. @param u the core
 * @param r the record @return OK, or the store's error */
int32_t u_hist_put(tpp_updates *u, const tpp_updates_record *r);
/** Ends the active attempt in an end state: the record, and the slot and staging are
 * released. @param u the core @param state the end state @param reason the reason
 * @param flags the flags @return OK, or the store's error */
int32_t u_end(tpp_updates *u, uint32_t state, uint32_t reason, uint32_t flags);
/** Starts a new record template for an attempt from the manifest in u->man (attempt_id,
 * slot, size, digest, versions, floor). @param u the core @param attempt_id the id of the
 * attempt @param target_slot the slot that receives the image @param from the running
 * version */
void u_new_attempt(tpp_updates *u, uint32_t attempt_id, uint32_t target_slot,
                   const tpp_updates_version *from);
/** The newest valid record of a log into out. @param u the core @param log a
 * tpp_updates_log @param out the record @return OK, NOT_FOUND (none), CORRUPT (damaged)
 */
int32_t u_newest(const tpp_updates *u, uint32_t log, tpp_updates_record *out);
/** The state of the attempt is one of 2 to 7 (not ended). @param u the core @return 1
 * when an attempt is active, else 0 */
int u_active(const tpp_updates *u);
/** Packs the blob of the manifest (attempt_id, body, signature, key_id, CRC) and stores
 * it. @param u the core @param attempt_id the id of the attempt @param body the body of
 * 108 bytes @param sig the signature of 64 bytes @param key_id the key id @return the
 * store's result */
int32_t u_store_manifest(tpp_updates *u, uint32_t attempt_id, const uint8_t *body,
                         const uint8_t *sig, uint32_t key_id);
/** Reads the blob back and checks its CRC and attempt_id; fills u->man and u->blob.
 * @param u the core @param attempt_id the attempt the blob must name @return OK,
 * NOT_FOUND, CORRUPT */
int32_t u_load_manifest(tpp_updates *u, uint32_t attempt_id);
/** Verifies the signature of the stored manifest again. @param u the core @return
 * TPP_UPDATES_REASON_NONE, or the reason */
uint32_t u_recheck_signature(tpp_updates *u);
/** Hashes the slot from 0 to size and compares with the manifest, one block per call.
 * @param u the core @return 0 while it goes on, 1 equal at the end, 2 different, 3 a read
 * failed */
uint32_t u_verify_step(tpp_updates *u);
/** One step of the read-back that ApplyUpdate started: one block; after the last, the
 * SWITCHING record, the boot mark and the date of the restart (rows 9 to 11). @param u
 * the core @return 1 when it did something */
int u_apply_step(tpp_updates *u);
/** One step of the upload path: a staged write, a checkpoint, the end of the image.
 * @param u the core @return 1 when it did something */
int u_upload_step(tpp_updates *u);
/** Releases the slot and the staging of the attempt (a begin that is open is closed).
 * @param u the core */
void u_release(tpp_updates *u);
/** One step of the trial: the health hook, the confirm, the timeout. @param u the core
 * @return 1 when it did something */
int u_trial_step(tpp_updates *u);
/** The time at which the trial wants a step: the next health call or the end of the
 * timeout, whichever is first. @param u the core @return the time in milliseconds */
uint64_t u_trial_wake(const tpp_updates *u);
/** Begins a trial: the timers, keep awake. @param u the core */
void u_trial_begin(tpp_updates *u);
/** Writes ROLLED_BACK with reason, then asks the platform to roll back and restarts.
 * @param u the core @param reason why @param flags the flags of the record @return OK, or
 * the store's error */
int32_t u_rollback(tpp_updates *u, uint32_t reason, uint32_t flags);
/** Is the running image the attempt's: the tags agree when both are set, else the version
 * equals to_version. @param u the core @param bi the boot info @return 1 when it is, else
 * 0 */
int u_running_is_attempts(const tpp_updates *u, const tpp_updates_boot_info *bi);
/** The restart that the core asked for: before_reboot, then the platform. @param u the
 * core */
void u_reboot(tpp_updates *u);

#endif /* TPP_UPDATES_SRC_INTERNAL_H_ */
