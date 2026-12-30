// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/run.h
 * The update procedure of the host, above the calls of host.h: tracking.md section 4 as code. Every pass of the loop begins with the two reads of the device (the status, and the
 * history when the latest attempt is not the updater's), then does the one step that the device's state asks for: offer, upload from the offset THE DEVICE reports, apply, confirm,
 * revert. A step that lost its answer is simply done again after the next read (service.md section 5), so a lost request, a lost reply, a session cut at any unit and a restart of
 * the device all lead to the same end. Every change of the record of the attempt goes to the sink of the application (tracking.md section 2). The first code has no store of its own.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_RUN_H_
#define TPP_UPDATES_RUN_H_

#include <stdint.h>

#include "tpp/updates/host.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The calls, as the record of the link errors names them. */
typedef enum tpp_updates_call {
    TPP_UPDATES_CALL_NONE = 0,    /**< no call */
    TPP_UPDATES_CALL_INSPECT = 1, /**< InspectUpdateStatus */
    TPP_UPDATES_CALL_OFFER = 2,   /**< OfferUpdate */
    TPP_UPDATES_CALL_UPLOAD = 3,  /**< UploadImage */
    TPP_UPDATES_CALL_APPLY = 4,   /**< ApplyUpdate */
    TPP_UPDATES_CALL_CONFIRM = 5, /**< ConfirmUpdate */
    TPP_UPDATES_CALL_REVERT = 6,  /**< RevertUpdate */
    TPP_UPDATES_CALL_CANCEL = 7,  /**< CancelUpdate */
    TPP_UPDATES_CALL_HISTORY = 8  /**< ReplayUpdateAttempts */
} tpp_updates_call;

/** How a run of the procedure ended (tracking.md section 2, outcome). */
typedef enum tpp_updates_outcome {
    TPP_UPDATES_OUTCOME_NONE = 0,        /**< still running */
    TPP_UPDATES_OUTCOME_CONFIRMED = 1,   /**< the new image is permanent */
    TPP_UPDATES_OUTCOME_ROLLED_BACK = 2, /**< the old image runs again; reason says why */
    TPP_UPDATES_OUTCOME_FAILED = 3,      /**< the attempt ended before the switch; reason says why */
    TPP_UPDATES_OUTCOME_CANCELLED = 4,   /**< CancelUpdate (reason CANCELLED) */
    TPP_UPDATES_OUTCOME_STALLED = 5,     /**< three segments in a row without a gained byte */
    TPP_UPDATES_OUTCOME_UNREACHABLE = 6, /**< no session or no answer within the limits of the run */
    TPP_UPDATES_OUTCOME_REFUSED = 7,     /**< the offer was refused; reason says why */
    TPP_UPDATES_OUTCOME_UNKNOWN = 8,     /**< the device holds no record of the attempt (a wiped store, or more than 8 attempts later) */
    TPP_UPDATES_OUTCOME_FOREIGN = 9,     /**< another attempt is active on the device; it is not touched */
    TPP_UPDATES_OUTCOME_READY = 10,      /**< the image is in and verified and the run was asked not to apply */
    TPP_UPDATES_OUTCOME_TRIAL = 11       /**< the new image runs in its trial and the run was asked to wait */
} tpp_updates_outcome;

/** What the run does in the trial. */
typedef enum tpp_updates_in_trial {
    TPP_UPDATES_IN_TRIAL_CONFIRM = 0, /**< calls ConfirmUpdate until the device says CONFIRMED or ends the trial */
    TPP_UPDATES_IN_TRIAL_REVERT = 1,  /**< calls RevertUpdate: the attempt ends ROLLED_BACK */
    TPP_UPDATES_IN_TRIAL_WAIT = 2     /**< stops with TPP_UPDATES_OUTCOME_TRIAL and leaves the trial to the caller */
} tpp_updates_in_trial;

/** Where the bytes of the image come from: read len bytes at offset into buf; OK, or a negative number. The run never asks for a byte at or beyond size. */
typedef struct tpp_updates_image {
    uint32_t size;                                                            /**< bytes of the image */
    uint32_t reserved;                                                        /**< zero; keeps the count of uint32_t members even (no padding on 64 bits) */
    void *user;                                                               /**< passed to read */
    int32_t (*read)(void *user, uint32_t offset, uint8_t *buf, uint32_t len); /**< the reader */
} tpp_updates_image;

/** One Link error that a call got. */
typedef struct tpp_updates_link_error {
    uint32_t call;  /**< a tpp_updates_call */
    int32_t status; /**< the status of the call, or a local result */
    uint64_t at_ms; /**< when (the clock of the record) */
} tpp_updates_link_error;

/** The most link errors a record keeps: the latest. */
#define TPP_UPDATES_RECORD_ERRORS 8u

/** The record that the host keeps of one attempt and gives to the sink at each change (tracking.md section 2). */
typedef struct tpp_updates_attempt {
    /** @{ */ uint32_t attempt_id, release_id; /**< the attempt, and the release of the updater's catalog it came from */              /** @} */
    /** @{ */ uint32_t state, reason; /**< the latest state and reason read from the device (tpp_updates_state, tpp_updates_reason) */ /** @} */
    /** @{ */ uint32_t offset, size; /**< the device's offset at the latest read, and the size of the image */                         /** @} */
    /** @{ */ tpp_updates_version from_version, to_version, running;
    /**< the version at the start, the offered one, the one that ran at the latest read */                                                             /** @} */
    /** @{ */ uint32_t bytes_sent, segments, resends; /**< bytes given to UploadImage, calls of UploadImage, bytes sent that the device already had */ /** @} */
    /** @{ */ uint32_t outcome, outcome_reason; /**< a tpp_updates_outcome (NONE while the run goes on) and the reason that goes with it */            /** @} */
    uint32_t reserved; /**< zero; keeps the count of uint32_t members even (no padding on 64 bits) */
    /** @{ */ uint64_t planned_ms, offered_ms, first_byte_ms, last_byte_ms, verified_ms, applied_ms, trial_ms, ended_ms, last_event_ms;
    /**< times of the clock of the record; 0: not yet */      /** @} */
    tpp_updates_link_error errors[TPP_UPDATES_RECORD_ERRORS]; /**< the latest link errors, oldest first once full */
    uint32_t error_count;                                     /**< errors seen in all, also those that no longer fit */
    uint32_t calls;                                           /**< calls made in all */
} tpp_updates_attempt;

/** Called at each change of the record. The record is the caller's; the sink must not keep the pointer. */
typedef void (*tpp_updates_sink)(void *user, const tpp_updates_attempt *rec);

/** What a run is asked to do. Zero the struct, set struct_size and abi_version, and the fields below; a zero limit takes the default. */
typedef struct tpp_updates_run {
    /** @{ */ uint32_t struct_size, abi_version; /**< sizeof and TPP_UPDATES_ABI_VERSION */                             /** @} */
    /** @{ */ uint32_t attempt_id, release_id; /**< the attempt (not 0) and the release of the catalog it comes from */ /** @} */
    const uint8_t *body;                                                                                                /**< the 108-byte manifest body */
    const uint8_t *signature;                                                                                           /**< the 64-byte signature */
    uint32_t key_id;                                                                                                    /**< the key of the device's table */
    uint32_t preferred_chunk; /**< 0, or the chunk size to ask for (a multiple of 16) */
    tpp_updates_image image;  /**< the image of the manifest */
    /// 1: ApplyUpdate when the device is READY (repeated while it stays READY, with a pause: the read-back runs on the device); 0: stop with READY
    uint32_t apply;
    uint32_t in_trial;               /**< a tpp_updates_in_trial */
    uint32_t poll_ms;                /**< the pause between two reads while the device works (default 500) */
    uint32_t connect_ms;             /**< how long to wait for the session before the outcome UNREACHABLE (default 60000) */
    uint32_t total_ms;               /**< the longest run (default 3600000) */
    uint32_t segment_ms;             /**< the longest UploadImage call (default 120000) */
    tpp_updates_sink sink;           /**< NULL, or called at each change of the record */
    void *sink_user;                 /**< passed to sink */
    uint64_t (*wall_ms)(void *user); /**< NULL, or the wall clock in UTC milliseconds for the times of the record (the clock of the io otherwise) */
} tpp_updates_run;

/** Runs the procedure until the attempt has an outcome (rec->outcome, not NONE). OK; INVALID_ARGUMENT for a bad run. Blocks, stepping the io of the host. @param h the host @param run the run @param rec receives the record of the attempt @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_host_run(tpp_updates_host *h, const tpp_updates_run *run, tpp_updates_attempt *rec);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_RUN_H_ */
