// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/hw/arduino/tests/fake.cpp The fake Arduino core: see Arduino.h and fake.hpp. Each function does what cores/esp32 of arduino-esp32 4.0.0 does, as far as hw/arduino can notice. @ingroup fw_hw */
#include "fake.hpp"

#include "Arduino.h"
#include "board.h"
extern "C" {
#include "internal.h"
}

namespace fake {

Chip chip;

void reset() { chip = Chip{}; }

/// What a pin reads now: a PWM pin reads the duty of its channel, an output its level, an input floats.
static int now(const Pad& p) {
  if (p.use == TPP_HW_ARDUINO_PWM) return kPwm + static_cast<int>(chip.live[p.channel]);
  return p.drives ? p.out : kFloating;
}

// Notes what every pad shows after a change: a frozen pad shows nothing new.
static void look() {
  for (Pad& p : chip.pads) {
    if (!p.held && (p.shown.empty() || p.shown.back() != now(p))) p.shown.push_back(now(p));
  }
}

int shows(std::uint32_t pin) { return chip.pads[pin].shown.empty() ? kFloating : chip.pads[pin].shown.back(); }

void drive(std::uint32_t pin, int level) {
  Pad& p = chip.pads[pin];
  const int before = p.in;
  p.in = level;
  const bool fits = (level > before && (p.edge & RISING) != 0) || (level < before && (p.edge & FALLING) != 0);
  if (!fits || p.isr == nullptr) return;
  if (p.arg == nullptr) {
    ++chip.bad_calls;  // the core calls the handler as a function without arguments
    return;
  }
  p.isr(p.arg);
}

/// The chip takes the pending duties at the end of a period (unless the test made the duty stick), then looks at the pins.
static void latch() {
  for (int c = 0; c < 8 && !chip.duty_stuck; ++c) chip.live[c] = chip.next[c];
  look();
}

}  // namespace fake

using fake::chip;
using fake::look;
using fake::Pad;

void pinMode(std::uint8_t pin, std::uint8_t mode) {
  if (chip.pin_fails) return;
  Pad& p = chip.pads[pin];
  p.use = TPP_HW_ARDUINO_GPIO;
  p.mode = mode;
  p.drives = (mode & 0x02) != 0;
  look();
}

void digitalWrite(std::uint8_t pin, std::uint8_t val) {
  Pad& p = chip.pads[pin];
  if (p.use == TPP_HW_ARDUINO_GPIO) p.out = val;  // nothing at all for any other pad
  look();
}

int digitalRead(std::uint8_t pin) {
  const Pad& p = chip.pads[pin];
  return p.drives ? p.out : p.in;
}

void attachInterruptArg(std::uint8_t pin, void (*handler)(void*), void* arg, int mode) {
  if (!chip.service) return;
  chip.pads[pin].isr = handler;
  chip.pads[pin].arg = arg;
  chip.pads[pin].edge = mode;
}

void detachInterrupt(std::uint8_t pin) {
  if (!chip.service) ++chip.bad_calls;
  chip.pads[pin].isr = nullptr;
  chip.pads[pin].edge = 0;
}

void delay(std::uint32_t ms) {
  chip.slept += ms;
  fake::latch();
}

std::int8_t digitalPinToAnalogChannel(std::uint8_t pin) { return pin >= 1 && pin <= 20 ? static_cast<std::int8_t>(pin - 1) : static_cast<std::int8_t>(-1); }

std::int32_t analogReadMilliVolts(std::uint8_t pin) {
  chip.adc_while_entropy += chip.entropy;
  if (chip.adc_fails) return 0;
  chip.pads[pin].use = TPP_HW_ARDUINO_ADC;
  chip.pads[pin].drives = false;
  look();
  return (chip.wifi && pin > 10) || !chip.calibrated ? 0 : chip.millivolts;
}

std::uint16_t analogRead(std::uint8_t) { return static_cast<std::uint16_t>(chip.bits < 12 ? chip.raw >> (12 - chip.bits) : chip.raw << (chip.bits - 12)); }

void analogReadResolution(std::uint8_t bits) {
  if (bits != 0 && bits <= 16) chip.bits = bits;
}

/// The pins that use PWM channel channel, or any channel when it is negative.
static int users(int channel) {
  int n = 0;
  for (const Pad& p : chip.pads) n += p.use == TPP_HW_ARDUINO_PWM && (channel < 0 || p.channel == channel) ? 1 : 0;
  return n;
}

bool ledcSetClockSource(ledc_clk_cfg_t source) {
  if (users(-1) != 0) return false;
  chip.apb = source == LEDC_USE_APB_CLK;
  return true;
}

ledc_clk_cfg_t ledcGetClockSource() { return chip.apb ? LEDC_USE_APB_CLK : LEDC_USE_XTAL_CLK; }

bool ledcAttach(std::uint8_t pin, std::uint32_t freq, std::uint8_t resolution) {
  const std::uint32_t clock = chip.apb ? 80000000u : 40000000u;
  if (chip.pads[pin].use == TPP_HW_ARDUINO_PWM || ((clock / freq) >> resolution) == 0u) return false;
  std::vector<std::uint64_t> timers;  // one for each pair of frequency and resolution
  const auto key = [](std::uint32_t f, std::uint32_t b) { return (static_cast<std::uint64_t>(f) << 8) | b; };
  const auto add = [&](std::uint64_t k) {
    for (const std::uint64_t t : timers) {
      if (t == k) return;
    }
    timers.push_back(k);
  };
  for (const Pad& p : chip.pads) {
    if (p.use == TPP_HW_ARDUINO_PWM) add(key(p.freq, p.bits));
  }
  add(key(freq, resolution));
  int channel = 0;
  while (channel < 8 && users(channel) != 0) ++channel;
  if (timers.size() > 4 || channel == 8) return false;
  Pad& p = chip.pads[pin];
  p.use = TPP_HW_ARDUINO_PWM;
  p.channel = channel;  // with the duty that the channel had last
  p.freq = freq;
  p.bits = resolution;
  chip.next[channel] = chip.live[channel];
  look();
  return true;
}

bool ledcWrite(std::uint8_t pin, std::uint32_t duty) {
  if (chip.pads[pin].use != TPP_HW_ARDUINO_PWM) return false;
  chip.next[chip.pads[pin].channel] = duty;  // from the next period on
  return true;
}

std::uint32_t ledcRead(std::uint8_t pin) { return chip.pads[pin].use == TPP_HW_ARDUINO_PWM ? chip.live[chip.pads[pin].channel] : 0u; }

bool ledcDetach(std::uint8_t pin) {
  if (chip.pads[pin].use != TPP_HW_ARDUINO_PWM) return false;
  chip.pads[pin].use = TPP_HW_ARDUINO_OTHER;  // the pad is on the output register again
  look();
  return true;
}

void fake_enter(portMUX_TYPE* mux) { chip.in_section += ++mux->depth; }
void fake_leave(portMUX_TYPE* mux) { chip.in_section -= mux->depth--; }

// The calls of esp32.h, over the same pads.
extern "C" {
int tpp_idf_pin_valid(uint32_t pin) { return pin < TPP_IDF_PINS && (pin < 22 || pin > 25); }
tpp_hw_arduino_use tpp_hw_arduino_pin_use(uint32_t pin) { return chip.pads[pin].use; }
void tpp_hw_arduino_level(uint32_t pin, int32_t level) { chip.pads[pin].out = level, look(); }
int tpp_hw_arduino_hold(uint32_t pin) {
  Pad& p = chip.pads[pin];
  if (chip.hold_fails) return 0;
  p.held = true;  // a PWM stops where it is in its period: at worst at the high level, whatever its duty is
  if (p.use == TPP_HW_ARDUINO_PWM) p.shown.push_back(chip.live[p.channel] != 0 ? 1 : 0);
  return 1;
}
void tpp_hw_arduino_release(uint32_t pin) { chip.pads[pin].held = false, look(); }
int tpp_hw_arduino_interrupts(void) { return (chip.service = !chip.service_fails) ? 1 : 0; }
int tpp_hw_arduino_adc_calibrated(uint32_t) { return chip.calibrated ? 1 : 0; }
int tpp_hw_arduino_adc_taken(uint32_t pin) { return chip.wifi && pin > 10 ? 1 : 0; }
void tpp_board_entropy_enable(void) { chip.entropy = 1; }
void tpp_board_entropy_disable(void) { chip.entropy = 0; }
}
