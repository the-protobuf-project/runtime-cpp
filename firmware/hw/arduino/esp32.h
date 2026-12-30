// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/esp32.h
 * What the Arduino implementation of tpp/hw.h needs and the Arduino API of
 * arduino-esp32 4.0.0 cannot say: a few calls of the chip's framework, in esp32.c and
 * nowhere else, so that pins.cpp, watch.cpp, adc.cpp and pwm.cpp use only the Arduino
 * API. Not an interface of the library: only the files of hw/arduino include it. It
 * includes no framework header, so a test on a computer gives these functions itself
 * (firmware/hw/arduino/tests).
 * @ingroup fw_hw */
#ifndef TPP_HW_ARDUINO_ESP32_H_
#define TPP_HW_ARDUINO_ESP32_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** What the core says that a pad is used for now (its peripheral manager). */
typedef enum tpp_hw_arduino_use {
    /// Nothing, or something that this library does not ask about.
    TPP_HW_ARDUINO_OTHER,
    TPP_HW_ARDUINO_GPIO, /**< A plain pin: pinMode took it. */
    TPP_HW_ARDUINO_PWM,  /**< A PWM output: ledcAttach took it. */
    TPP_HW_ARDUINO_ADC   /**< An ADC input: analogReadMilliVolts took it. */
} tpp_hw_arduino_use;

/** What pin, a valid one, is used for now. The Arduino calls that set a pin up answer
 * nothing, so this says whether they worked. Any task or interrupt. @param pin the pin
 * @return what it is used for */
tpp_hw_arduino_use tpp_hw_arduino_pin_use(uint32_t pin);

/** Writes the output register of pin, a valid one, also when the pad is no output yet or
 * a peripheral has it: digitalWrite does nothing then. Any task or interrupt. @param pin
 * the pin @param level the level, 0 or 1 */
void tpp_hw_arduino_level(uint32_t pin, int32_t level);

/** Freezes the pad of pin: it goes on showing what it shows now, whatever is set up
 * behind it. 1 when it worked. Not from an interrupt. @param pin the pin @return 1, or 0
 */
int tpp_hw_arduino_hold(uint32_t pin);

/** Ends the freeze of tpp_hw_arduino_hold; does nothing for a pad that is not frozen. Not
 * from an interrupt. @param pin the pin */
void tpp_hw_arduino_release(uint32_t pin);

/** Makes the interrupt service of the pins, once; 1 when it is there. attachInterruptArg
 * would make it too, but could not say that it failed. Not from an interrupt. @return 1,
 * or 0 */
int tpp_hw_arduino_interrupts(void);

/** 1 when pin is read by ADC2 and Wi-Fi is on, which takes ADC2 away. It does not bring
 * Wi-Fi into a program that has none. Not from an interrupt. @param pin the pin @return
 * 1, or 0 */
int tpp_hw_arduino_adc_taken(uint32_t pin);

/**
 * 1 when the readings of pin, which has an ADC, can be turned into millivolts: the chip
 * has calibration data and ESP-IDF finds the memory for them. It makes a calibration as
 * the core does and gives it back (ESP-IDF allocates; this library does not). Not from an
 * interrupt. @param pin the pin @return 1, or 0
 */
int tpp_hw_arduino_adc_calibrated(uint32_t pin);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_ARDUINO_ESP32_H_ */
