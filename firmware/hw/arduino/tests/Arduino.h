// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/Arduino.h
 * A small stand-in for the Arduino core of the ESP32-S3 on a computer: only what
 * hw/arduino calls, with the numbers and the types of arduino-esp32 4.0.0. fake.cpp does
 * what the core's own source does, the surprises too, and fake.hpp lets a test look. It
 * is not the core: it shows what our files ask for, not what a chip does.
 * @ingroup fw_hw */
#ifndef TPP_TESTS_ARDUINO_H_
#define TPP_TESTS_ARDUINO_H_

#include <cstdint>

/// The low level.
#define LOW 0x0
/// The high level.
#define HIGH 0x1
/// An input with no pull.
#define INPUT 0x01
/// An output that drives both levels.
#define OUTPUT 0x03
/// An input with the pull-up.
#define INPUT_PULLUP 0x05
/// An input with the pull-down.
#define INPUT_PULLDOWN 0x09
/// An output that only pulls low.
#define OUTPUT_OPEN_DRAIN 0x13
/// No interrupt.
#define DISABLED 0x00
/// An interrupt when the level goes high.
#define RISING 0x01
/// An interrupt when the level goes low.
#define FALLING 0x02
/// An interrupt at both edges.
#define CHANGE 0x03
/// Puts a function into the fast memory of the chip; nothing here.
#define ARDUINO_ISR_ATTR

/// Sets the mode of a pin.
void pinMode(std::uint8_t pin, std::uint8_t mode);
/// Sets the level of an output.
void digitalWrite(std::uint8_t pin, std::uint8_t val);
/// Reads the level of a pin.
int digitalRead(std::uint8_t pin);
/// Calls handler with arg at an edge of the pin.
void attachInterruptArg(std::uint8_t pin, void (*handler)(void*), void* arg, int mode);
/// Ends the interrupt of a pin.
void detachInterrupt(std::uint8_t pin);
/// Waits.
void delay(std::uint32_t ms);

/// The channel of the ADC of a pin; -1 when it has none.
std::int8_t digitalPinToAnalogChannel(std::uint8_t pin);
/// Reads a voltage; 0 also when it failed.
std::int32_t analogReadMilliVolts(std::uint8_t pin);
/// Reads the raw number of the ADC.
std::uint16_t analogRead(std::uint8_t pin);
/// Sets the bits that analogRead scales its number to, 1 to 16.
void analogReadResolution(std::uint8_t bits);

/// The clocks of the LEDC that matter here.
enum ledc_clk_cfg_t {
  LEDC_USE_APB_CLK = 4,
  LEDC_USE_XTAL_CLK = 10
};
/// Chooses the clock of the LEDC.
bool ledcSetClockSource(ledc_clk_cfg_t source);
/// The clock of the LEDC.
ledc_clk_cfg_t ledcGetClockSource();
/// Gives a pin a channel with this frequency and resolution.
bool ledcAttach(std::uint8_t pin, std::uint32_t freq, std::uint8_t resolution);
/// Sets the duty of a pin.
bool ledcWrite(std::uint8_t pin, std::uint32_t duty);
/// The duty that the channel of a pin shows.
std::uint32_t ledcRead(std::uint8_t pin);
/// Takes the channel from a pin.
bool ledcDetach(std::uint8_t pin);

/// The critical section of FreeRTOS: the fake counts how deep it is.
struct portMUX_TYPE {
  int depth;  ///< How often it is held.
};
/// A lock that nobody holds.
#define portMUX_INITIALIZER_UNLOCKED {0}
/// Takes the lock.
void fake_enter(portMUX_TYPE* mux);
/// Gives the lock back.
void fake_leave(portMUX_TYPE* mux);
/// Enters the section from a task.
#define portENTER_CRITICAL(m) fake_enter(m)
/// Leaves the section from a task.
#define portEXIT_CRITICAL(m) fake_leave(m)
/// Enters the section from an interrupt.
#define portENTER_CRITICAL_ISR(m) fake_enter(m)
/// Leaves the section from an interrupt.
#define portEXIT_CRITICAL_ISR(m) fake_leave(m)

#endif  // TPP_TESTS_ARDUINO_H_
