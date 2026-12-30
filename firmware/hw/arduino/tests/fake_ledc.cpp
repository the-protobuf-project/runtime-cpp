// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/fake_ledc.cpp The PWM of the fake Arduino core (the
 * ledc calls of Arduino.h), as cores/esp32 of arduino-esp32 4.0.0 does it, as far as
 * hw/arduino can notice. @ingroup fw_hw */
#include <vector>

#include "Arduino.h"
#include "fake.hpp"

using fake::chip;
using fake::look;
using fake::Pad;

/// The pins that use PWM channel channel, or any channel when it is negative.
static int users(int channel) {
  int n = 0;
  for (const Pad& p : chip.pads) {
    n += p.use == TPP_HW_ARDUINO_PWM && (channel < 0 || p.channel == channel) ? 1 : 0;
  }
  return n;
}

/// Picks the clock of the PWM; false while a pin uses a channel.
bool ledcSetClockSource(ledc_clk_cfg_t source) {
  if (users(-1) != 0) {
    return false;
  }
  chip.apb = source == LEDC_USE_APB_CLK;
  return true;
}

/// The clock of the PWM.
ledc_clk_cfg_t ledcGetClockSource() {
  return chip.apb ? LEDC_USE_APB_CLK : LEDC_USE_XTAL_CLK;
}

/// Makes pin a PWM output of freq and resolution on a free channel and timer; false when
/// it cannot.
bool ledcAttach(std::uint8_t pin, std::uint32_t freq, std::uint8_t resolution) {
  const std::uint32_t clock = chip.apb ? 80000000u : 40000000u;
  if (chip.pads[pin].use == TPP_HW_ARDUINO_PWM || ((clock / freq) >> resolution) == 0u) {
    return false;
  }
  std::vector<std::uint64_t> timers;  // one for each pair of frequency and resolution
  const auto key = [](std::uint32_t f, std::uint32_t b) {
    return (static_cast<std::uint64_t>(f) << 8) | b;
  };
  const auto add = [&](std::uint64_t k) {
    for (const std::uint64_t t : timers) {
      if (t == k) {
        return;
      }
    }
    timers.push_back(k);
  };
  for (const Pad& p : chip.pads) {
    if (p.use == TPP_HW_ARDUINO_PWM) {
      add(key(p.freq, p.bits));
    }
  }
  add(key(freq, resolution));
  int channel = 0;
  while (channel < 8 && users(channel) != 0) {
    ++channel;
  }
  if (timers.size() > 4 || channel == 8) {
    return false;
  }
  Pad& p = chip.pads[pin];
  p.use = TPP_HW_ARDUINO_PWM;
  p.channel = channel;  // with the duty that the channel had last
  p.freq = freq;
  p.bits = resolution;
  chip.next[channel] = chip.live[channel];
  look();
  return true;
}

/// Sets the duty of the PWM of pin, from its next period on; false when pin is no PWM.
bool ledcWrite(std::uint8_t pin, std::uint32_t duty) {
  if (chip.pads[pin].use != TPP_HW_ARDUINO_PWM) {
    return false;
  }
  chip.next[chip.pads[pin].channel] = duty;  // from the next period on
  return true;
}

/// The duty that the PWM of pin shows now, or 0 when pin is no PWM.
std::uint32_t ledcRead(std::uint8_t pin) {
  return chip.pads[pin].use == TPP_HW_ARDUINO_PWM ? chip.live[chip.pads[pin].channel]
                                                  : 0u;
}

/// Gives pin back to its output register; false when pin is no PWM.
bool ledcDetach(std::uint8_t pin) {
  if (chip.pads[pin].use != TPP_HW_ARDUINO_PWM) {
    return false;
  }
  chip.pads[pin].use = TPP_HW_ARDUINO_OTHER;  // the pad is on the output register again
  look();
  return true;
}
