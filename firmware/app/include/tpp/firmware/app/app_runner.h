// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/include/tpp/firmware/app/app_runner.h
 * The runner in the C interface of the firmware library (app.h, which includes it): the
 * alarms, the posted records, the life state, the watchdog and the restart. Unless a
 * function says otherwise it is called on the runner's task. Results are 0 or a negative
 * Link code (tpp/link/codes.h).
 * @ingroup fw_app */
#ifndef TPP_FIRMWARE_APP_RUNNER_H_
#define TPP_FIRMWARE_APP_RUNNER_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The runner of the program: the one task that runs the alarms, the posted records and
 * the link. The application gets a pointer to it. */
typedef struct tpp_fw_runner tpp_fw_runner;

/** What an alarm calls, on the runner's task: user is the pointer given with it, now_ms
 * the time of the runner. */
typedef void (*tpp_fw_alarm_fn)(void* user, uint64_t now_ms);
/** What a posted record calls, on the runner's task: what happened and one number. */
typedef void (*tpp_fw_record_fn)(void* user, uint32_t what, uint32_t value);

/** The life states; the numbers are those of the C++ tpp::fw::Life and never change. A
 * later library may have more. */
typedef enum tpp_fw_life {
  TPP_FW_LIFE_BOOT = 0,      /**< The outputs go to their safe levels. */
  TPP_FW_LIFE_CHECK = 1,     /**< The parts are started. */
  TPP_FW_LIFE_LINK_WAIT = 3, /**< Waiting for a peer. */
  TPP_FW_LIFE_RUNNING = 4,   /**< The session is open: the methods are served. */
  TPP_FW_LIFE_LINK_LOST = 5, /**< The session was lost. */
  TPP_FW_LIFE_SAFE =
      7 /**< The crash loop: every output is safe and the application does not run. */
} tpp_fw_life;

/** The time of the runner's last round, in milliseconds: what the alarms count in. 0 for
 * a NULL. @param runner the runner @return the time of the runner's last round, in
 * milliseconds */
uint64_t tpp_fw_runner_now(const tpp_fw_runner* runner);
/** The life state now; TPP_FW_LIFE_BOOT for a NULL. @param runner the runner @return the
 * life state now */
tpp_fw_life tpp_fw_runner_life(const tpp_fw_runner* runner);
/** Calls fn(user, now) once at the time when_ms. Writes the alarm's id to *id unless id
 * is NULL. WOULD_BLOCK when every alarm is in use; INVALID_ARGUMENT for a NULL runner or
 * fn. @param runner the runner @param when_ms the time to call it, in the runner's ms
 * @param fn the function to call @param user passed to fn @param id receives the alarm's
 * id, or NULL @return 0, or a negative Link code */
int32_t tpp_fw_runner_once(tpp_fw_runner* runner, uint64_t when_ms, tpp_fw_alarm_fn fn,
                           void* user, uint32_t* id);
/** Calls fn(user, now) every period_ms, the first time one period from now. The rest is
 * as for tpp_fw_runner_once; INVALID_ARGUMENT for a period of 0 too. @param runner the
 * runner @param period_ms the period, in ms @param fn the function to call @param user
 * passed to fn @param id receives the alarm's id, or NULL @return 0, or a negative Link
 * code */
int32_t tpp_fw_runner_every(tpp_fw_runner* runner, uint64_t period_ms, tpp_fw_alarm_fn fn,
                            void* user, uint32_t* id);
/** Cancels an alarm; NOT_FOUND when it is gone already. @param runner the runner
 * @param id the alarm @return 0, or a negative Link code */
int32_t tpp_fw_runner_cancel(tpp_fw_runner* runner, uint32_t id);
/** Sets the one function that posted records are given to; a NULL fn takes it away.
 * INVALID_ARGUMENT for a NULL runner. @param runner the runner @param fn the function, or
 * NULL @param user passed to fn @return 0, or a negative Link code */
int32_t tpp_fw_runner_on_record(tpp_fw_runner* runner, tpp_fw_record_fn fn, void* user);
/**
 * Hands a record to the runner from any task and wakes it. WOULD_BLOCK when the queue is
 full (the record is dropped and counted). The top bit of what belongs to
 * the library: INVALID_ARGUMENT when it is set.
 @param runner the runner @param what what the record is @param value its value @return 0,
 or a negative Link code */
int32_t tpp_fw_runner_post(tpp_fw_runner* runner, uint32_t what, uint32_t value);
/** The same from an interrupt. @param runner the runner @param what what the record is
 * @param value its value @return 0, or a negative Link code */
int32_t tpp_fw_runner_post_from_isr(tpp_fw_runner* runner, uint32_t what, uint32_t value);
/** Feeds the watchdog; a handler that takes long calls it between its pieces.
 * @param runner the runner */
void tpp_fw_runner_feed(tpp_fw_runner* runner);
/** Restarts the chip. It returns only when that failed (or on the simulated chip).
 * @param runner the runner @return a negative Link code: it returns only when the restart
 * failed
 */
int32_t tpp_fw_runner_restart(tpp_fw_runner* runner);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_APP_RUNNER_H_ */
