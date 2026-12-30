// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/include/tpp/updates/app.h
 * What the application supplies to the core besides the platform: the hooks (what "works" means, whether an update may start, what to do before a restart), the clock, and the
 * settings of the confirm (docs/updates/platform-app.md sections 1 and 3, states.md section 5). A hook never calls the core or Link; every table must outlive the core.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_APP_H_
#define TPP_UPDATES_APP_H_

#include <stdint.h>

#include "tpp/updates/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The answer of the health hook. */
typedef enum tpp_updates_health {
    TPP_UPDATES_HEALTH_OK = 0,      /**< the new image works */
    TPP_UPDATES_HEALTH_NOT_YET = 1, /**< not known yet; ask again */
    TPP_UPDATES_HEALTH_FAILED = 2   /**< it does not work; roll back */
} tpp_updates_health;

/** The answer of the precheck hook. */
typedef enum tpp_updates_gate {
    TPP_UPDATES_GATE_OK = 0,         /**< an update may proceed */
    TPP_UPDATES_GATE_BUSY = 1,       /**< not now: the product is doing something that must not be cut */
    TPP_UPDATES_GATE_BATTERY_LOW = 2 /**< not now: the supply is too low for a flash write */
} tpp_updates_gate;

/** What the application decides. Every member is required. */
typedef struct tpp_updates_hooks {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    void *user;                                                                                          /**< passed to every function */
    /** Called at an offer, at the first chunk of an upload call and at apply. Returns a tpp_updates_gate and sets *retry_after_s (0 when unknown). Must not block for more than a few ms. */
    int32_t (*precheck)(void *user, uint32_t *retry_after_s);
    /** Called in a trial, at most once a second. Returns a tpp_updates_health. The application puts here what "works" means, including whether its link opened again. */
    int32_t (*health)(void *user);
    /** on = 1 at the start of a trial and on = 0 at its end: the product must not enter a deep sleep or any state that resets the device while it is on. */
    void (*keep_awake)(void *user, int on);
    /** Called before every restart that the core asks for (apply, rollback): flush logs, close the radio. May block for up to one second. */
    void (*before_reboot)(void *user);
    /** Called for every record the core writes, for logs and for the application's own use. Must not block. */
    void (*on_record)(void *user, const uint8_t record[96]);
} tpp_updates_hooks;

/** Who confirms a trial boot: the updater, the device itself, or either. 0 is INVALID_ARGUMENT. */
typedef enum tpp_updates_confirm_mode {
    TPP_UPDATES_CONFIRM_HOST = 1,        /**< health OK and ConfirmUpdate */
    TPP_UPDATES_CONFIRM_SELF = 2,        /**< health OK for healthy_ms */
    TPP_UPDATES_CONFIRM_HOST_OR_SELF = 3 /**< health OK and either of the two */
} tpp_updates_confirm_mode;

/** The settings of the confirm (states.md section 5). */
typedef struct tpp_updates_confirm {
    uint32_t mode;             /**< a tpp_updates_confirm_mode */
    uint32_t healthy_ms;       /**< time the health hook must stay OK for SELF, 1000 to 3600000 */
    uint32_t trial_timeout_ms; /**< time from the start of a trial to a rollback, at least healthy_ms */
} tpp_updates_confirm;

/** The clock of the core. */
typedef struct tpp_updates_clock_ops {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof and TPP_UPDATES_ABI_VERSION */ /** @} */
    void *user;                                                                                          /**< passed to every function */
    /** Milliseconds from a monotonic clock that starts at boot and never goes back. It may be the clock that is given to Link. It is not a wall clock; the device has none. After a deep sleep that loses the RAM it starts again, which is a restart. */
    uint64_t (*now_ms)(void *user);
} tpp_updates_clock_ops;

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_APP_H_ */
