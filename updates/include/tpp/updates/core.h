// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/core.h
 * The device core of the updates capability: the state machine of docs/updates/states.md over the platform tables, the journal and the manifest checks. The application gives the
 * memory and the tables; the core allocates nothing and holds no global. The calls below are what the generated service handlers (OfferUpdate, UploadImage, ApplyUpdate,
 * ConfirmUpdate, RevertUpdate, CancelUpdate, InspectUpdateStatus, ReplayUpdateAttempts) make; the application calls tpp_updates_init, tpp_updates_start and tpp_updates_poll.
 * Everything is called from one thread of control. The device writes a record before every step that cannot be undone and reads it after a restart (states.md).
 * @ingroup updates_api */
#ifndef TPP_UPDATES_CORE_H_
#define TPP_UPDATES_CORE_H_

#include <stdint.h>

#include "tpp/updates/app.h"
#include "tpp/updates/codes.h"
#include "tpp/updates/crypto.h"
#include "tpp/updates/journal.h"
#include "tpp/updates/manifest.h"
#include "tpp/updates/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The device core; its content is private and sits in the memory that the application gives. */
typedef struct tpp_updates tpp_updates;

/** Everything the core needs, in one struct. Every pointer must outlive the core; none is copied. */
typedef struct tpp_updates_config {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    const tpp_updates_boot_ops *boot;                                                                    /**< which image runs, trial, confirm (platform.h) */
    const tpp_updates_slot_ops *slot;                                                                    /**< the slot that receives the image (platform.h) */
    const tpp_updates_store_ops *store;   /**< the journal, the history and the manifest (platform.h) */
    const tpp_updates_crypto_ops *crypto; /**< digest and signature (crypto.h) */
    const tpp_updates_clock_ops *clock;   /**< milliseconds since boot (app.h) */
    const tpp_updates_hooks *hooks;       /**< what the application decides (app.h) */
    uint8_t product_id[16];               /**< the build family; compared with the manifest */
    uint8_t audience_id[16];              /**< this device's audience id, or zeros */
    uint32_t hw_rev;                      /**< hardware revision of this board, 0 to 31 */
    uint32_t staging_count;               /**< S, the staging buffers (1 to 8), at least the stream_window of the link */
    uint32_t max_chunk;                   /**< the largest chunk: a multiple of 16, 16 to 240 */
    tpp_updates_confirm confirm;          /**< the settings of the confirm */
} tpp_updates_config;

/** The answer of an offer, of the opening of an upload and of an apply (OfferUpdateResponse and its kin). */
typedef struct tpp_updates_reply {
    uint32_t decision;           /**< a tpp_updates_decision */
    uint32_t reason;             /**< a tpp_updates_reason: why REFUSED, else none */
    uint32_t state;              /**< a tpp_updates_state: the state after the call */
    uint32_t offset;             /**< where the updater continues: the durable or live offset */
    uint32_t chunk_size;         /**< the chunk size of the attempt; 0 when refused */
    uint32_t current_attempt_id; /**< the attempt that blocks the offer, for ATTEMPT_ACTIVE */
    uint32_t retry_after_s;      /**< a hint for BUSY and BATTERY_LOW; 0 when unknown */
} tpp_updates_reply;

/** What InspectUpdateStatus reports: the device's facts and the latest attempt. */
typedef struct tpp_updates_status {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    tpp_updates_version running;                                                                         /**< the running version */
    uint32_t security_floor;                                                                             /**< the lowest security_version accepted */
    uint32_t slot_capacity;                                                                              /**< the largest image */
    uint32_t max_chunk;                                                                                  /**< the largest chunk */
    uint32_t state;                 /**< a tpp_updates_state; IDLE when there is no record */
    uint32_t reason;                /**< a tpp_updates_reason for an end state */
    uint32_t attempt_id;            /**< of the latest attempt, 0 when none */
    uint32_t offset;                /**< the live offset while downloading, else the recorded one */
    uint32_t size;                  /**< the size of the image of the attempt */
    tpp_updates_version to_version; /**< the version offered */
    uint32_t failures;              /**< failed attempts since the last restart */
    uint32_t logs_damaged;          /**< bit 0 the journal, bit 1 the history: every offer is refused with STORE_ERROR while one is set */
    uint32_t running_confirmed;     /**< 1 when the running image is confirmed, 0 in a trial boot */
    /// the bits of DeviceInfo.capabilities: 0 resume, 1 trial boot, 2 rollback, 3 Ed25519, 4 ECDSA P-256, 5 host confirm, 6 self confirm
    uint32_t capabilities;
    uint32_t erase_size;              /**< the erase unit of the target slot */
    uint32_t hw_rev;                  /**< the hardware revision of this board */
    uint8_t product_id[16];           /**< the build family of this device */
    tpp_updates_version from_version; /**< the version that ran when the latest attempt began */
    uint32_t security_version;        /**< of the latest attempt */
    uint32_t reset_reason;            /**< the tpp_updates_reset that a ROLLED_BACK record holds, else 0 */
    uint32_t staging_count;           /**< S: the staging buffers of the core, the most chunks that wait to be written */
    uint8_t image_digest[32];         /**< SHA-256 of the image of the latest attempt */
} tpp_updates_status;

/** Bytes of memory that tpp_updates_init needs for cfg: the state, the staging buffers and the hash context. A negative result for a bad cfg. @param cfg the configuration @return the bytes, or a negative result for a bad cfg */
int32_t tpp_updates_memory_size(const tpp_updates_config *cfg);
/** Builds the core in memory (aligned to TPP_UPDATES_ALIGN, memory_len at least the size above) and gives it in *out. Does not touch the platform. @param memory the caller memory, aligned to TPP_UPDATES_ALIGN @param memory_len its bytes @param cfg the configuration @param out receives the core @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_init(void *memory, uint32_t memory_len, const tpp_updates_config *cfg, tpp_updates **out);
/** Reads the journal and the boot info and applies the restore table of states.md section 4. Call it once, before the first poll and before the link opens. May block. @param u the core @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_start(tpp_updates *u);
/** Does at most one step (a write, a checkpoint, a block of the digest, a hook, a record, the restart) and returns the time (now_ms scale) at which it wants to run again: 0 at once, UINT64_MAX never. @param u the core @return the time, on the now_ms scale, to run again: 0 at once, UINT64_MAX never */
uint64_t tpp_updates_poll(tpp_updates *u);

/** InspectUpdateStatus. OK. @param u the core @param out receives the status @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_status_get(tpp_updates *u, tpp_updates_status *out);
/** ReplayUpdateAttempts: the index-th valid record of the history, newest first. OK, NOT_FOUND past the last. @param u the core @param index the place in the history, 0 for the newest @param out receives the record @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_history_get(tpp_updates *u, uint32_t index, tpp_updates_record *out);
/**
 * OfferUpdate: the checks of manifest.md section 3, then the manifest and an OFFERED record (states.md row 1). A refusal is OK with decision REFUSED. INVALID_ARGUMENT for a bad attempt_id or preferred_chunk.
 * An attempt_id that is the latest attempt's or is in the history, in any state, is answered first, before the precheck and the checks of the manifest (service.md section 5): the same manifest is a repeat,
 * ALREADY_ACCEPTED with the state the attempt has now (an ended one: chunk_size 0, the offset of its record, current_attempt_id 0) and nothing starts; another manifest is E_ALREADY_EXISTS.
 @param u the core @param attempt_id the attempt @param body the manifest body @param body_len its length @param key_id the key the signature is checked with @param sig the signature @param sig_len its length @param preferred_chunk the updater's chunk size, 0 for none @param out receives the reply @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_offer(tpp_updates *u, uint32_t attempt_id, const uint8_t *body, uint32_t body_len, uint32_t key_id, const uint8_t *sig, uint32_t sig_len,
                          uint32_t preferred_chunk, tpp_updates_reply *out);
/** The start of an UploadImage call: the precheck (REFUSED with BUSY or BATTERY_LOW), then OFFERED becomes DOWNLOADING (row 2). reply->offset is where the updater sends from. BAD_STATE when no upload is possible. @param u the core @param attempt_id the attempt @param out receives the reply, with the offset to send from @return the start of an UploadImage call */
int32_t tpp_updates_upload_open(tpp_updates *u, uint32_t attempt_id, tpp_updates_reply *out);
/** One chunk of an UploadImage call. It must start at the next expected offset, hold 1 to chunk_size bytes, a multiple of 16 unless it ends the image. WOULD_BLOCK when no staging buffer is free, INVALID_ARGUMENT, BAD_STATE. @param u the core @param attempt_id the attempt @param offset the offset of the chunk @param data the chunk @param len its length @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_upload(tpp_updates *u, uint32_t attempt_id, uint32_t offset, const uint8_t *data, uint32_t len);
/** The staging buffers that are free: the credit that the service gives the updater. @param u the core @return the free staging buffers */
uint32_t tpp_updates_credit(const tpp_updates *u);
/**
 * ApplyUpdate (states.md section 2, rows 9 to 11): the precheck, the manifest of the store and its signature again (journal.md section 5, steps 1 and 2), then ACCEPTED with the state
 * still READY: ACCEPTED does not mean switched. The read-back of the slot (step 3) runs in the polls, one block each; at its end the core writes SWITCHING, marks the slot for one
 * trial boot and restarts after reboot_delay_ms (0: 1000), or ends the attempt FAILED (DIGEST_MISMATCH, SLOT_ERROR, BOOT_ERROR): the outcome is read from the status or the event, never
 * from the reply. A refusal of the precheck is REFUSED with BUSY or BATTERY_LOW; a store or signature failure in the call is REFUSED with the reason and the attempt FAILED.
 * A repeat is ALREADY_ACCEPTED with the state: while the read-back runs, and in SWITCHING, TRIAL or CONFIRMED of this attempt. A power cut or a restart clears the read-back (RAM only):
 * the attempt is READY and a new apply starts it from the start. tpp_updates_cancel ends it. INVALID_ARGUMENT for another attempt; BAD_STATE in any other state.
 @param u the core @param attempt_id the attempt @param reboot_delay_ms the wait before the restart, 0 for the default @param out receives the reply @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_apply(tpp_updates *u, uint32_t attempt_id, uint32_t reboot_delay_ms, tpp_updates_reply *out);
/** ConfirmUpdate: the updater's part of the confirm of a trial. BAD_STATE unless TRIAL (or already CONFIRMED). @param u the core @param attempt_id the attempt @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_confirm_trial(tpp_updates *u, uint32_t attempt_id);
/** RevertUpdate: gives up a trial and restarts on the old image. BAD_STATE unless TRIAL. @param u the core @param attempt_id the attempt @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_revert(tpp_updates *u, uint32_t attempt_id);
/** CancelUpdate: ends an attempt before the switch with FAILED (CANCELLED). BAD_STATE from SWITCHING on and when none is active. @param u the core @param attempt_id the attempt @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_cancel(tpp_updates *u, uint32_t attempt_id);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_CORE_H_ */
