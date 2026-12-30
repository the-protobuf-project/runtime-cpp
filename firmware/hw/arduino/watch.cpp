// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/watch.cpp
 * tpp_hw_pin_watch over attachInterruptArg and detachInterrupt. Compiled for the
 * ESP32-S3, never run on a board.
 *
 * The interrupt runs on the core that made the interrupt service, which need not be the
 * core of the runner: the watch of a pin is changed and copied inside a critical section,
 * as in hw/esp-idf/watch.c. The argument of the interrupt is the address of the watch and
 * never the number of the pin: the core calls the handler with no argument when the
 * argument is NULL, and pin 0 would be that. The core also clears its handler and then
 * the argument without a lock, so an interrupt on the other core can still arrive with no
 * argument, which is whatever the register held: on_edge takes only the address of a
 * watch. The service allocates once, at the first watch; this file does not allocate.
 * @ingroup fw_hw */
#include <Arduino.h>

#include <cstdint>
#include <cstring>
#include <type_traits>

extern "C" {
#include "internal.h"
}
#include "esp32.h"

namespace {

/// The watch of one pin; a null post means none.
struct Watch {
  tpp_hw_post_fn post;  ///< What the interrupt calls.
  void* ctx;            ///< The first argument of post.
  std::uint32_t what;   ///< The second argument of post.
};

/// The watches, one for each pin; changed and copied only under s_lock.
Watch s_watch[TPP_IDF_PINS];
/// Guards s_watch between a task and the interrupt.
portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

/// The interrupt of a watched pin: reads the level at the edge and calls post, outside
/// the critical section. @param arg the watch of the pin, in s_watch
void ARDUINO_ISR_ATTR on_edge(void* arg) {
  const std::uintptr_t at = reinterpret_cast<std::uintptr_t>(arg) -
                            reinterpret_cast<std::uintptr_t>(
                                s_watch);  // below the array it wraps to a large number
  if (at >= sizeof s_watch || at % sizeof(Watch) != 0u) {
    return;
  }
  const Watch* const w = static_cast<const Watch*>(arg);
  portENTER_CRITICAL_ISR(&s_lock);
  const Watch copy = *w;
  portEXIT_CRITICAL_ISR(&s_lock);
  if (copy.post == nullptr) {
    return;
  }
  const auto pin = static_cast<std::uint8_t>(w - s_watch);
  (void)copy.post(
      copy.ctx, copy.what,
      digitalRead(pin) != LOW ? 1u : 0u);  // a full queue is the post function's to count
}

/// Sets the watch of pin. @param pin the pin @param next the new watch
void put(std::uint32_t pin, const Watch& next) {
  portENTER_CRITICAL(&s_lock);
  s_watch[pin] = next;
  portEXIT_CRITICAL(&s_lock);
}

}  // namespace

extern "C" {

void tpp_idf_watch_stop(uint32_t pin) {
  if (pin >= TPP_IDF_PINS || s_watch[pin].post == nullptr) {
    return;  // never watched: the interrupt service may not even exist
  }
  detachInterrupt(static_cast<std::uint8_t>(pin));
  put(pin, Watch{});
}

/** tpp_hw_pin_watch over attachInterruptArg: see tpp/hw.h. */
int32_t tpp_hw_pin_watch(uint32_t pin, tpp_hw_edge edge, uint32_t what,
                         tpp_hw_post_fn post, void* ctx) {
  std::underlying_type_t<tpp_hw_edge> asked =
      0;  // a caller in C can pass any number, and C++ may not read such an enum
  std::memcpy(&asked, &edge, sizeof asked);
  const int when = asked == TPP_HW_EDGE_RISING    ? RISING
                   : asked == TPP_HW_EDGE_FALLING ? FALLING
                   : asked == TPP_HW_EDGE_BOTH    ? CHANGE
                                                  : DISABLED;
  if (!tpp_idf_pin_valid(pin) || (when == DISABLED && asked != TPP_HW_EDGE_NONE) ||
      (when != DISABLED && post == nullptr)) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  if (!tpp_idf_pin_is_input(pin)) {
    return TPP_LINK_E_BAD_STATE;
  }
  tpp_idf_watch_stop(pin);  // no interrupt while the new watch is put together
  if (when == DISABLED) {
    return TPP_LINK_OK;
  }
  if (!tpp_hw_arduino_interrupts()) {
    return TPP_LINK_E_IO;  // attachInterruptArg answers nothing
  }
  put(pin, Watch{post, ctx, what});
  attachInterruptArg(static_cast<std::uint8_t>(pin), on_edge, &s_watch[pin], when);
  return TPP_LINK_OK;
}

}  // extern "C"
