// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/pwm.cpp
 * tpp_hw_pwm_setup, tpp_hw_pwm_write and tpp_hw_pwm_stop over ledcAttach, ledcWrite and
 * ledcDetach, so that a sketch may use those for pins of its own: the core shares the
 * timers and channels out. Compiled for the ESP32-S3, never run on a board.
 *
 * The first duty. ledcAttach has no argument for it: the pad would show the last duty of
 * that channel until ledcWrite, and the new one only from the next period on. So the pad
 * is frozen first (gpio_hold_en), the PWM is set up behind it, and the pad is let go when
 * the timer says that the duty has arrived: one period, 100 ms at 10 Hz. Until then the
 * pad shows its safe level, from tpp_hw_pin_setup. A restart in between leaves the pad
 * frozen at that level, and tpp_hw_pin_setup lets it go.
 *
 * Another frequency for a running PWM is the same again: the PWM is taken off, the pad
 * shows its safe level (never a piece of the old period, which could be a full high), and
 * the new PWM comes after its first period. So the output pauses for up to 100 ms at 10
 * Hz. When the new frequency is refused the old one comes back in the same way, with the
 * old duty; should that fail too, the pad stays at its safe level and tpp_hw_pwm_write
 * answers BAD_STATE.
 *
 * The clock is APB, for 1000 steps of duty at every frequency (hw/esp-idf/pwm_math.h).
 * When the sketch has a PWM running already, the core refuses the change and its clock is
 * the crystal at 40 MHz: from 39 kHz on the duty then has 512 steps. A sketch that sets
 * the CPU below 80 MHz changes APB, and with it the frequency of a PWM.
 * @ingroup fw_hw */
#include <Arduino.h>

#include <cstdint>

extern "C" {
#include "internal.h"
#include "pwm_math.h"
}
#include "esp32.h"
#include "tpp/hw_analog.h"

namespace {

/// One PWM pin.
struct Slot {
  bool used;           ///< The slot is in use.
  std::uint8_t pin;    ///< Its pin.
  std::uint32_t freq;  ///< Its frequency in hertz.
  std::uint32_t bits;  ///< The resolution of its timer.
  std::uint32_t duty;  ///< The last duty that was asked for, in parts per thousand.
};

/// The PWM pins at the same time: one for each timer of the chip, so that each may have a
/// frequency of its own.
Slot s_slot[4];

/// The slot of pin, or nullptr. @param pin the pin @return its slot, or nullptr
Slot* slot_of(std::uint32_t pin) {
  for (Slot& s : s_slot) {
    if (s.used && s.pin == pin) {
      return &s;
    }
  }
  return nullptr;
}

/// A free slot, or nullptr. @return the slot, or nullptr
Slot* free_slot() {
  for (Slot& s : s_slot) {
    if (!s.used) {
      return &s;
    }
  }
  return nullptr;
}

/// True while pin is a PWM output: tpp_hw_pin_setup takes the pad away. @param pin the
/// pin @return true while it is a PWM output
bool running(std::uint32_t pin) {
  return tpp_hw_arduino_pin_use(pin) == TPP_HW_ARDUINO_PWM;
}

/// The resolution for freq with the clock that the core uses now. @param freq the
/// frequency @return the resolution, in bits
std::uint32_t bits_for(std::uint32_t freq) {
  (void)ledcSetClockSource(LEDC_USE_APB_CLK);  // refused while a PWM of the sketch runs
  return tpp_idf_pwm_bits(ledcGetClockSource() == LEDC_USE_APB_CLK
                              ? freq
                              : 2u * freq);  // 40 MHz is half of 80
}

/// Waits until the timer has taken duty over: at the next period. False when it does not.
/// @param pin the pin @param freq the frequency @param duty the duty, as the timer has it
/// @return true when it took it over
bool arrived(std::uint8_t pin, std::uint32_t freq, std::uint32_t duty) {
  for (std::uint32_t left = 2000u / freq + 3u; ledcRead(pin) != duty; --left) {
    if (left == 0u) {
      return false;
    }
    delay(1);
  }
  return true;
}

/// Attaches the frozen pad of s with its frequency and its duty. When that fails the pad
/// is on its output register: the safe level. @param s the slot
/// @return TPP_LINK_OK, BUSY when the sketch has the timers or the channels, or IO
std::int32_t attach(const Slot& s) {
  const std::uint32_t duty = tpp_idf_pwm_duty(s.duty, s.bits);
  if (!ledcAttach(s.pin, s.freq, static_cast<std::uint8_t>(s.bits))) {
    return TPP_LINK_E_BUSY;  // the sketch has the timers or the channels
  }
  if (ledcWrite(s.pin, duty) && arrived(s.pin, s.freq, duty)) {
    return TPP_LINK_OK;
  }
  (void)ledcDetach(s.pin);
  return TPP_LINK_E_IO;
}

/// Takes a PWM off its pad, which is then a steady low. @param pin the pin @return what
/// ledcDetach gives
bool detach(std::uint8_t pin) {
  tpp_hw_arduino_level(pin, 0);
  return ledcDetach(pin);
}

}  // namespace

extern "C" {

/** tpp_hw_pwm_setup over ledcAttach: see tpp/hw_analog.h. */
int32_t tpp_hw_pwm_setup(uint32_t pin, uint32_t freq_hz, uint32_t start_permille) {
  if (!tpp_idf_pin_valid(pin) || freq_hz < TPP_HW_PWM_MIN_HZ ||
      freq_hz > TPP_HW_PWM_MAX_HZ || start_permille > TPP_HW_PWM_FULL) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  Slot* const had = slot_of(pin);
  if (had != nullptr && running(pin) && had->freq == freq_hz) {
    return tpp_hw_pwm_write(pin, start_permille);
  }
  Slot* const s = had != nullptr ? had : free_slot();
  if (s == nullptr) {
    return TPP_LINK_E_BUSY;
  }
  // Another frequency is a new attach: ledcChangeFrequency would change every pin that
  // shares the timer. The detach comes before the freeze: the pad is then at its safe
  // level.
  const bool changing = had != nullptr && running(pin);
  if (changing && !ledcDetach(s->pin)) {
    return TPP_LINK_E_IO;
  }
  std::int32_t rc = tpp_hw_arduino_hold(pin) ? TPP_LINK_OK : TPP_LINK_E_IO;
  if (rc == TPP_LINK_OK) {
    const Slot next{true, static_cast<std::uint8_t>(pin), freq_hz, bits_for(freq_hz),
                    start_permille};
    rc = attach(next);
    if (rc == TPP_LINK_OK) {
      *s = next;
    }
  }
  if (rc != TPP_LINK_OK && changing) {
    (void)attach(
        *s);  // a pin that had a PWM keeps it, with the frequency and the duty it had
  }
  tpp_hw_arduino_release(pin);
  return rc;
}

/** tpp_hw_pwm_write over ledcWrite: see tpp/hw_analog.h. */
int32_t tpp_hw_pwm_write(uint32_t pin, uint32_t permille) {
  if (!tpp_idf_pin_valid(pin) || permille > TPP_HW_PWM_FULL) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  Slot* const s = slot_of(pin);
  if (s == nullptr || !running(pin)) {
    return TPP_LINK_E_BAD_STATE;
  }
  if (!ledcWrite(s->pin, tpp_idf_pwm_duty(permille, s->bits))) {
    return TPP_LINK_E_IO;
  }
  s->duty = permille;
  return TPP_LINK_OK;
}

/** tpp_hw_pwm_stop over ledcDetach: see tpp/hw_analog.h. After tpp_hw_pin_setup the core
 * has detached the pad already, and only the slot is left to free. */
int32_t tpp_hw_pwm_stop(uint32_t pin) {
  if (!tpp_idf_pin_valid(pin)) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  Slot* const s = slot_of(pin);
  if (s == nullptr) {
    return TPP_LINK_OK;
  }
  if (running(pin) && !detach(s->pin)) {
    return TPP_LINK_E_IO;
  }
  s->used = false;
  return TPP_LINK_OK;
}

}  // extern "C"
