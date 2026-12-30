// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/internal.h
 * What the files of the ESP-IDF hw implementation share with each other: the pin numbers
 * of the chip, the mode that a pin was set up in, the end of a pin watch, and the source
 * of the random numbers. It is not an interface of the library: only the files of
 * hw/esp-idf include it, and no framework header is included here, so it compiles as
 * plain C11.
 * @ingroup fw_hw */
#ifndef TPP_HW_ESP_IDF_INTERNAL_H_
#define TPP_HW_ESP_IDF_INTERNAL_H_

#include <stdint.h>

#include "tpp/hw.h"

/** How many pin numbers the ESP32-S3 has, 0 to 48 (pins.c checks it against
 * SOC_GPIO_PIN_COUNT of ESP-IDF). Some numbers inside are not pins (22 to 25). */
#define TPP_IDF_PINS 49u

/** The result of tpp_idf_pin_mode for a pin that tpp_hw_pin_setup has not set up since
 * the chip started. */
#define TPP_IDF_PIN_UNSET 0u

/** The result of tpp_idf_pin_mode for a pin in the mode m (a tpp_hw_pin_mode): the mode
 * plus one, so that zero stays "not set up". */
#define TPP_IDF_PIN_MODE(m) ((uint32_t)(m) + 1u)

/** True (1) when pin is a GPIO of the ESP32-S3: 0 to 21 and 26 to 48. Any task or
 * interrupt. @param pin the number @return 1, or 0 */
int tpp_idf_pin_valid(uint32_t pin);

/** The mode that tpp_hw_pin_setup gave pin, as TPP_IDF_PIN_MODE, or TPP_IDF_PIN_UNSET
 * (also for a number that is no pin). Any task or interrupt. @param pin the pin @return
 * the mode */
uint32_t tpp_idf_pin_mode(uint32_t pin);

/** True (1) when pin was set up as an input of any kind (tpp_idf_pin_mode says so). Any
 * task or interrupt. @param pin the pin @return 1, or 0 */
int tpp_idf_pin_is_input(uint32_t pin);

/** True (1) when pin was set up as an output, push-pull or open drain. Any task or
 * interrupt. @param pin the pin @return 1, or 0 */
int tpp_idf_pin_is_output(uint32_t pin);

/** Ends the watch of pin, if it has one: no interrupt, no call of post. Does nothing for
 * a pin with no watch, and needs no interrupt service then. Not from an interrupt.
 * @param pin the pin */
void tpp_idf_watch_stop(uint32_t pin);

/** Lets the ADC feed the random numbers from now on. The first call counts; nothing
 * happens after tpp_hw_radio_starts. Task of the runner, as for the next two. */
void tpp_idf_entropy_start(void);

/** Before a reading of the ADC: the ADC feeds nothing until tpp_idf_entropy_resume. */
void tpp_idf_entropy_pause(void);

/** After the reading: the ADC feeds the random numbers again, if it did and no radio has
 * taken over. */
void tpp_idf_entropy_resume(void);

#ifdef TPP_HW_ARDUINO
/** 1 when the store did not start cleanly before the Arduino core had it: store.c then
 * answers IO until a restart. Only the Arduino build has it (hw/arduino/start.c). Any
 * task. */
int tpp_hw_arduino_store_refused(void);
#endif

#endif /* TPP_HW_ESP_IDF_INTERNAL_H_ */
