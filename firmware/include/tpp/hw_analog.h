// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/include/tpp/hw_analog.h
 * The analog group of the hw functions (a later group of tpp/hw.h, in a header of its
 * own): reading a voltage on one pin, and a PWM output on one pin. The rules of tpp/hw.h
 * hold here too: every function returns 0 (TPP_LINK_OK) or a negative Link code, a chip
 * that cannot do a function answers UNSUPPORTED, none may be called from an interrupt.
 * The pin table of the board (boards/NAME/pins.yaml) says which pins have an ADC and
 * which can carry a PWM; the build refuses a wiring that names another pin, so these
 * functions refuse it too, but never as the only check.
 * @ingroup fw_api */
#ifndef TPP_HW_ANALOG_H_
#define TPP_HW_ANALOG_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The duty of a PWM output is counted in parts per thousand: 0 is always low, this is
 * always high. */
#define TPP_HW_PWM_FULL 1000u

/**
 * The lowest PWM frequency, in hertz. The timers of the ESP32-S3 share one clock, and the
 * clock that keeps 1000 steps of duty at TPP_HW_PWM_MAX_HZ does not divide down to less
 * than this (hw/esp-idf/pwm_math.h). Something slower is a blink: use an alarm and an
 * output.
 */
#define TPP_HW_PWM_MIN_HZ 10u

/** The highest PWM frequency that every implementation accepts, in hertz. */
#define TPP_HW_PWM_MAX_HZ 40000u

/**
 * Reads the voltage on pin into *mv, in millivolts, as one conversion that is ready when
 the function returns. The first call for a pin sets its ADC channel up
 * (the framework may allocate then; the library does not). The range is what the chip's
 ADC measures (about 0 to 3100 mV on the ESP32-S3); a value outside it is
 * not an error. INVALID_ARGUMENT for a pin the chip lacks or a NULL mv; UNSUPPORTED when
 the pin has no ADC; BUSY when the ADC is used by something else (Wi-Fi
 * on ADC2); IO when the conversion fails. Not from an interrupt.
 @param pin the pin number @param mv receives the voltage, in millivolts @return
 TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_adc_read_mv(uint32_t pin, uint32_t *mv);

/**
 * Makes pin a PWM output of freq_hz, with the high level for start_permille parts per
 thousand of every period (0 to TPP_HW_PWM_FULL), in one action: from this
 * call on the pin shows no other duty. 0 is a steady low and TPP_HW_PWM_FULL a steady
 high. A second call for the same pin sets the frequency and the duty again
 * and keeps its channel; with another frequency the pin may show another duty for a
 moment. INVALID_ARGUMENT for a pin the chip lacks, a frequency outside TPP_HW_PWM_MIN_HZ
 to TPP_HW_PWM_MAX_HZ, or a duty above TPP_HW_PWM_FULL; BUSY when no
 * channel is left for one more pin (the ESP32-S3 has four timers, so four pins);
 UNSUPPORTED when the chip has no PWM; IO when the framework refuses.
 @param pin the pin number @param freq_hz the frequency, in Hz @param start_permille the
 duty from this action on, 0 to TPP_HW_PWM_FULL @return TPP_LINK_OK, or an error code as
 above */
int32_t tpp_hw_pwm_setup(uint32_t pin, uint32_t freq_hz, uint32_t start_permille);

/**
 * Sets the duty of a PWM pin: the high level for permille parts per thousand of every
 period. INVALID_ARGUMENT for a pin the chip lacks or a duty above
 * TPP_HW_PWM_FULL; BAD_STATE when tpp_hw_pwm_setup has not made pin a PWM output; IO when
 the framework refuses.
 @param pin the pin number @param permille the duty, 0 to TPP_HW_PWM_FULL @return
 TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_pwm_write(uint32_t pin, uint32_t permille);

/**
 * Ends the PWM of pin and gives its channel back, so that another pin can have it. Give
 the pin its new mode with tpp_hw_pin_setup first: that takes the pad away from
 * the PWM, so the pad shows nothing of this call. Without it the pad is a steady low. OK
 also when pin is no PWM output. INVALID_ARGUMENT for a pin the chip lacks;
 * IO when the framework refuses, and the channel then stays with the pin.
 @param pin the pin number @return TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_pwm_stop(uint32_t pin);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_ANALOG_H_ */
