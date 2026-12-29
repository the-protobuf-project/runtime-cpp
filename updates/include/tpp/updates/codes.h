// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/codes.h
 * The numbers of the updates capability: the ABI version, the results of its functions, and the enumerations that its records and its service share
 * (docs/updates/messages.md section 2 of the link repository). The values of the enumerations are those of the proto tpp.updates.v1 and never change.
 * Results are the numbers of tpp/link/codes.h where the meaning is the same; this header repeats them so that it stands alone (a test compares them).
 * @ingroup updates_api */
#ifndef TPP_UPDATES_CODES_H_
#define TPP_UPDATES_CODES_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** ABI version of the structs of the updates headers, (major << 16) | minor. */
#define TPP_UPDATES_ABI_VERSION 0x00010000u
/** Alignment of the memory that tpp_updates_init takes, as TPP_LINK_ALIGN. */
#define TPP_UPDATES_ALIGN 8u

/** Result: done. Same number as TPP_LINK_OK. */
#define TPP_UPDATES_OK 0
/** Result: nothing can be taken now (no staging buffer is free); ask again after the next poll. As TPP_LINK_E_WOULD_BLOCK. */
#define TPP_UPDATES_E_WOULD_BLOCK (-1)
/** Result: an argument or a configuration is not valid. As TPP_LINK_E_INVALID_ARGUMENT. */
#define TPP_UPDATES_E_INVALID_ARGUMENT (-2)
/** Result: the call does not fit the state of the core, the slot or the boot. As TPP_LINK_E_BAD_STATE. */
#define TPP_UPDATES_E_BAD_STATE (-5)
/** Result: there is nothing at that place (a record past the oldest, no blob). As TPP_LINK_E_NOT_FOUND. */
#define TPP_UPDATES_E_NOT_FOUND (-10)
/** Result: the platform or the crypto cannot do it. As TPP_LINK_E_UNSUPPORTED. */
#define TPP_UPDATES_E_UNSUPPORTED (-13)
/** Result: a flash or store operation failed. As TPP_LINK_E_IO. */
#define TPP_UPDATES_E_IO (-14)
/** Result: the slot or the store has no room (an image larger than the slot, a full ring that cannot be erased). */
#define TPP_UPDATES_E_NO_SPACE (-64)
/** Result: the platform refused the image or the request on its own rules (for example the check of esp_ota_end). */
#define TPP_UPDATES_E_REJECTED (-65)
/** Result of verify: the signature does not verify. */
#define TPP_UPDATES_E_BAD_SIGNATURE (-66)
/** Result of verify: the application has no key for key_id. */
#define TPP_UPDATES_E_UNKNOWN_KEY (-67)
/** Result of a read: the content failed a check of the platform (a flash read error, an ECC failure). */
#define TPP_UPDATES_E_CORRUPT (-68)
/** Result of an offer: the attempt_id is the latest attempt's or is in the history, with another manifest (service.md section 5); the glue answers the status ALREADY_EXISTS. */
#define TPP_UPDATES_E_ALREADY_EXISTS (-69)

/** The states of an attempt (UpdateState). 2 to 10 are the ones a record can hold. */
typedef enum tpp_updates_state {
    TPP_UPDATES_STATE_UNSPECIFIED = 0,  /**< never sent */
    TPP_UPDATES_STATE_IDLE = 1,         /**< no active attempt; derived, never stored */
    TPP_UPDATES_STATE_OFFERED = 2,      /**< an offer was accepted; no byte received */
    TPP_UPDATES_STATE_DOWNLOADING = 3,  /**< receiving the image */
    TPP_UPDATES_STATE_VERIFYING = 4,    /**< all bytes are in the slot; the digest is being checked */
    TPP_UPDATES_STATE_READY = 5,        /**< the digest matched; nothing boots from the slot yet */
    TPP_UPDATES_STATE_SWITCHING = 6,    /**< the slot is being marked for one trial boot, then the device restarts */
    TPP_UPDATES_STATE_TRIAL = 7,        /**< the new image runs once and is not yet confirmed */
    TPP_UPDATES_STATE_CONFIRMED = 8,    /**< end: the new image is permanent */
    TPP_UPDATES_STATE_ROLLED_BACK = 9,  /**< end: the old image runs again */
    TPP_UPDATES_STATE_FAILED = 10       /**< end: the attempt ended before the switch, or the switch did not happen */
} tpp_updates_state;

/** The reasons of a refusal, a failure and a rollback (UpdateReason). */
typedef enum tpp_updates_reason {
    TPP_UPDATES_REASON_NONE = 0,                  /**< no reason (UNSPECIFIED) */
    TPP_UPDATES_REASON_BUSY = 1,                  /**< the application's precheck says not now */
    TPP_UPDATES_REASON_BATTERY_LOW = 2,           /**< the application's precheck says the battery is too low */
    TPP_UPDATES_REASON_ATTEMPT_ACTIVE = 3,        /**< another attempt has not ended */
    TPP_UPDATES_REASON_TRIAL_PENDING = 4,         /**< the running image is not confirmed */
    TPP_UPDATES_REASON_TOO_MANY_FAILURES = 5,     /**< five attempts failed since the last restart */
    TPP_UPDATES_REASON_BAD_MANIFEST = 6,          /**< length, magic, layout, a flag bit, size zero */
    TPP_UPDATES_REASON_BAD_SIGNATURE = 7,         /**< the signature does not verify */
    TPP_UPDATES_REASON_UNKNOWN_KEY = 8,           /**< the application has no key for key_id */
    TPP_UPDATES_REASON_WRONG_PRODUCT = 9,         /**< product_id differs */
    TPP_UPDATES_REASON_WRONG_HARDWARE = 10,       /**< hw_mask lacks this board's revision */
    TPP_UPDATES_REASON_WRONG_AUDIENCE = 11,       /**< audience is not zero and not this device's */
    TPP_UPDATES_REASON_UNSUPPORTED_TARGET = 12,   /**< target is not 0 */
    TPP_UPDATES_REASON_TOO_LARGE = 13,            /**< the size exceeds the capacity of the slot */
    TPP_UPDATES_REASON_DOWNGRADE = 14,            /**< the version is lower than the running version */
    TPP_UPDATES_REASON_SECURITY_VERSION_LOW = 15, /**< the security version is below the floor */
    TPP_UPDATES_REASON_MIN_VERSION = 16,          /**< the running version is below min_current_version */
    TPP_UPDATES_REASON_UNSUPPORTED_ALG = 17,      /**< digest_alg or sig_alg is not supported by the crypto */
    TPP_UPDATES_REASON_UNSUPPORTED_PLATFORM = 18, /**< the platform cannot boot a slot once on trial */
    TPP_UPDATES_REASON_SAME_IMAGE = 19,           /**< the same version and the same digest, or no digest to compare */
    TPP_UPDATES_REASON_CANCELLED = 20,            /**< failure: CancelUpdate */
    TPP_UPDATES_REASON_DIGEST_MISMATCH = 21,      /**< failure: the digest read back differs from the manifest */
    TPP_UPDATES_REASON_SIGNATURE_RECHECK = 22,    /**< failure: the signature failed again at apply */
    TPP_UPDATES_REASON_SLOT_ERROR = 23,           /**< failure: a write, read or erase of the slot failed */
    TPP_UPDATES_REASON_PLATFORM_REJECTED = 24,    /**< failure: the platform's own image check refused the slot */
    TPP_UPDATES_REASON_STORE_ERROR = 25,          /**< failure: the journal could not be written or read */
    TPP_UPDATES_REASON_BOOT_ERROR = 26,           /**< failure: the boot interface refused to mark the slot */
    TPP_UPDATES_REASON_TRIAL_RESET = 30,          /**< rollback: a reset before the confirm */
    TPP_UPDATES_REASON_HEALTH_FAILED = 31,        /**< rollback: the health hook said no */
    TPP_UPDATES_REASON_CONFIRM_TIMEOUT = 32,      /**< rollback: no confirm within the trial timeout */
    TPP_UPDATES_REASON_HOST_ROLLBACK = 33,        /**< rollback: RevertUpdate */
    TPP_UPDATES_REASON_NOT_SWITCHED = 34,         /**< rollback: SWITCHING was written and no trial was seen */
    TPP_UPDATES_REASON_VERSION_MISMATCH = 35      /**< rollback: the image that booted is not the offered one */
} tpp_updates_reason;

/** The answer to an offer or an apply (Decision). */
typedef enum tpp_updates_decision {
    TPP_UPDATES_DECISION_UNSPECIFIED = 0,       /**< never sent */
    TPP_UPDATES_DECISION_ACCEPTED = 1,          /**< taken now */
    TPP_UPDATES_DECISION_ALREADY_ACCEPTED = 2,  /**< the same attempt and manifest were taken before */
    TPP_UPDATES_DECISION_REFUSED = 3            /**< a policy refusal; the reason says which */
} tpp_updates_decision;

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_CODES_H_ */
