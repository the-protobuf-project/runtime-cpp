// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/app/include/tpp/firmware/app/app.h
 * The C interface of the firmware library, for an application written in plain C
 * (firmware.yaml: "language: c"). It is thin: every function calls the C++ library
 * (tpp/firmware.hpp), which holds the parts, the runner and all behaviour. The generated
 * NAME.app.h gives the owner the application (its parts and its runner) and the table of
 * handlers; the owner writes the handlers.
 *
 * There is no opaque storage to size here: a tpp_fw_led, a tpp_fw_button, a tpp_fw_analog
 * and a tpp_fw_dimmer are handles (one or two pointers) on a part that the C++ side
 * keeps, and a tpp_fw_runner is only ever a pointer. No heap. Unless a function says
 * otherwise it is called on the runner's task: in a handler, an alarm or a record
 * function.
 *
 * Results are int32_t: 0 (TPP_LINK_OK) or a negative Link code (TPP_LINK_E_*,
 * tpp/link/codes.h). What a handler returns is the status of the call: 0, or a status of
 * the same header (TPP_LINK_STATUS_INVALID_ARGUMENT, ...; 1 to 16). A negative code or
 * any other number reaches the caller as TPP_LINK_STATUS_INTERNAL.
 * @ingroup fw_app */
#ifndef TPP_FIRMWARE_APP_H_
#define TPP_FIRMWARE_APP_H_

#include <stdbool.h>
#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The functions of one kind of LED (private: the library fills it). */
typedef struct tpp_fw_led_ops tpp_fw_led_ops;

/** A handle on an LED part, plain (kind: gpio) or addressable (kind: ws2812): the
 * application code is the same for both. The generated application fills it. */
typedef struct tpp_fw_led {
  const tpp_fw_led_ops* ops; /**< Private: the functions of this kind of LED. */
  void* part;                /**< Private: the part. */
} tpp_fw_led;

/** Switches the LED on or off; 0 or a negative Link code (the LED is then as it was).
 * INVALID_ARGUMENT for a NULL or an empty handle. @param led the LED @param on true to
 * switch it on @return 0, or a negative Link code */
int32_t tpp_fw_led_set(const tpp_fw_led* led, bool on);
/**
 * Shows a colour on an addressable LED: the light of red, green and blue, 0 (dark) to
 255; 20 to 60 is comfortable on a desk. 0 or a negative Link code (the LED is then
 * as it was). UNSUPPORTED for a plain LED, which has no colour; INVALID_ARGUMENT for a
 NULL or an empty handle.
 @param led the LED @param red the light of red, 0 to 255 @param green the light of green,
 0 to 255 @param blue the light of blue, 0 to 255 @return 0, or a negative Link code */
int32_t tpp_fw_led_show(const tpp_fw_led* led, uint8_t red, uint8_t green, uint8_t blue);
/** True when the LED is on now; false for a NULL or an empty handle, and when the pin
 * cannot be read. @param led the LED @return true when the LED is on now */
bool tpp_fw_led_is_on(const tpp_fw_led* led);
/** The result of the last hw call of the LED: 0 or a negative Link code. INVALID_ARGUMENT
 * for a NULL or an empty handle. @param led the LED @return 0, or a negative Link code */
int32_t tpp_fw_led_status(const tpp_fw_led* led);

/** A handle on a button (part: button). The generated application fills it, and calls the
 * owner's NAME_pressed and NAME_released when the debounced state changed. */
typedef struct tpp_fw_button {
  const void* part; /**< Private: the part. */
} tpp_fw_button;

/** True while the button is pressed (the debounced state); false for a NULL or an empty
 * handle. @param button the button @return true while the button is pressed (the
 * debounced state) */
bool tpp_fw_button_is_pressed(const tpp_fw_button* button);
/** The result of the last hw call of the button: 0 or a negative Link code.
 * INVALID_ARGUMENT for a NULL or an empty handle. @param button the button @return 0, or
 * a negative Link code */
int32_t tpp_fw_button_status(const tpp_fw_button* button);

/** A handle on an analog sensor (part: analog): one ADC pin, read in millivolts. The
 * generated application fills it. */
typedef struct tpp_fw_analog {
  void* part; /**< Private: the part. */
} tpp_fw_analog;

/**
 * Reads the voltage now into *mv, in millivolts; 0 or a negative Link code. A refusal
 leaves *mv and the last good reading as they were and makes
 * tpp_fw_analog_is_valid false. INVALID_ARGUMENT, and no reading, for a NULL mv and for a
 NULL or an empty handle.
 @param sensor the sensor @param mv receives the voltage, in millivolts @return 0, or a
 negative Link code */
int32_t tpp_fw_analog_read(const tpp_fw_analog* sensor, uint32_t* mv);
/** The last good reading, in millivolts; 0 before the first, and for a NULL or an empty
 * handle. @param sensor the sensor @return the last good reading, in millivolts */
uint32_t tpp_fw_analog_last_mv(const tpp_fw_analog* sensor);
/** True when the last read worked; false for a NULL or an empty handle. @param sensor the
 * sensor @return true when the last read worked */
bool tpp_fw_analog_is_valid(const tpp_fw_analog* sensor);
/** The result of the last hw call of the sensor: 0 or a negative Link code.
 * INVALID_ARGUMENT for a NULL or an empty handle. @param sensor the sensor @return 0, or
 * a negative Link code */
int32_t tpp_fw_analog_status(const tpp_fw_analog* sensor);

/** The most the value of a dimmer can be: fully on. */
#define TPP_FW_DIMMER_FULL 1000u

/** A handle on a dimmer (part: dimmer): one PWM output, a dimmed lamp or the enable pin
 * of a motor driver. The generated application fills it. */
typedef struct tpp_fw_dimmer {
  void* part; /**< Private: the part. */
} tpp_fw_dimmer;

/**
 * Sets the value, 0 (off) to TPP_FW_DIMMER_FULL (fully on), whatever the active level of
 the pin; 0 or a negative Link code (the value is then as it was).
 * INVALID_ARGUMENT for more than that, which leaves the status as it was too, and for a
 NULL or an empty handle.
 @param dimmer the dimmer @param value the value, 0 to TPP_FW_DIMMER_FULL @return 0, or a
 negative Link code */
int32_t tpp_fw_dimmer_set(const tpp_fw_dimmer* dimmer, uint32_t value);
/** The value that was set last and worked (the safe value before that); 0 for a NULL or
 * an empty handle. @param dimmer the dimmer @return the value that was set last and
 * worked (the safe value before that) */
uint32_t tpp_fw_dimmer_value(const tpp_fw_dimmer* dimmer);
/** The safe value, 0 or TPP_FW_DIMMER_FULL; 0 for a NULL or an empty handle.
 * @param dimmer the dimmer @return the safe value, 0 or TPP_FW_DIMMER_FULL */
uint32_t tpp_fw_dimmer_safe_value(const tpp_fw_dimmer* dimmer);
/** The result of the last hw call of the dimmer: 0 or a negative Link code.
 * INVALID_ARGUMENT for a NULL or an empty handle. @param dimmer the dimmer @return 0, or
 * a negative Link code */
int32_t tpp_fw_dimmer_status(const tpp_fw_dimmer* dimmer);

/** A handle on a setting that is a number or an enum. The generated application has one
 * for each such field of the message Settings, by name. */
typedef struct tpp_fw_number_setting {
  void* settings; /**< Private: the settings of the device. */
  /// Private: the number of the field; as wide as the pointer, so that no chip has a gap
  /// here.
  intptr_t number;
} tpp_fw_number_setting;
/** The value that holds now, inside its range: what a host wrote, else the default. 0 for
 * a NULL or an empty handle. @param setting the setting @return the value now, inside its
 * range */
int64_t tpp_fw_number_setting_get(const tpp_fw_number_setting* setting);

/** A handle on a setting that is yes or no. */
typedef struct tpp_fw_flag_setting {
  void* settings; /**< Private: the settings of the device. */
  /// Private: the number of the field; as wide as the pointer, so that no chip has a gap
  /// here.
  intptr_t number;
} tpp_fw_flag_setting;
/** The value that holds now; false for a NULL or an empty handle. @param setting the
 * setting @return the value now */
bool tpp_fw_flag_setting_get(const tpp_fw_flag_setting* setting);

/** The most bytes of a setting. */
#define TPP_FW_SETTING_MAX_BYTES 16
/** The value of a setting that is bytes. The bytes after size are 0. */
typedef struct tpp_fw_setting_bytes {
  uint32_t size;                           /**< How many bytes count. */
  uint8_t bytes[TPP_FW_SETTING_MAX_BYTES]; /**< The bytes; text has no 0 at its end. */
} tpp_fw_setting_bytes;
/** A handle on a setting that is bytes. */
typedef struct tpp_fw_bytes_setting {
  void* settings; /**< Private: the settings of the device. */
  /// Private: the number of the field; as wide as the pointer, so that no chip has a gap
  /// here.
  intptr_t number;
} tpp_fw_bytes_setting;
/** The value that holds now, a secret one too; no bytes when nobody wrote it, and for a
 * NULL or an empty handle. @param setting the setting @return the bytes of the value now
 */
tpp_fw_setting_bytes tpp_fw_bytes_setting_get(const tpp_fw_bytes_setting* setting);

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

/**
 * For a firmware with both USB and Bluetooth (config/bluetooth.ini: enabled =
 switchable): which one the device uses from its next start on; tpp_fw_runner_restart
 makes
 * that now. 0: it is kept in the flash. UNSUPPORTED when the firmware does not have both.
 @param on true for Bluetooth, false for USB @return 0, or a negative Link code */
int32_t tpp_fw_use_bluetooth(bool on);
/** True when the link of such a firmware runs over Bluetooth now; false over USB, and
 * when the firmware does not have both. @return true when the link of such a firmware
 * runs over Bluetooth now */
bool tpp_fw_on_bluetooth(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_APP_H_ */
