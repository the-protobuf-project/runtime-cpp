// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/pins/src/pin_desk.cpp pin_desk.cpp: the pin commands over tpp/hw.h,
 * each after the pin rules. @ingroup fw_pins */
#include "tpp/firmware/pins/pin_desk.hpp"

#include "pin_codes.hpp"
#include "tpp/firmware/pins/pin_memory.hpp"

namespace tpp::fw {
using namespace pins;

const PinDesk::Row* PinDesk::find(std::int32_t pin) const {
  for (const Row& r : rows_) {
    if (r.pin >= 0 && r.pin == pin) {
      return &r;
    }
  }
  return nullptr;
}

PinDesk::Row* PinDesk::place(std::int32_t pin) {
  Row* row = find(pin);
  for (Row& r : rows_) {
    if (row == nullptr && r.pin < 0) {
      row = &r;
    }
  }
  return row;
}

Ending PinDesk::change(Row& row, std::int32_t pin, tpp_hw_pin_mode mode,
                       std::uint8_t safe_level) {
  const auto p = static_cast<std::uint32_t>(pin);
  if (row.watched) {
    (void)tpp_hw_pin_watch(p, TPP_HW_EDGE_NONE, 0, nullptr, nullptr);
  }
  row.watched = false;
  const std::int32_t rc = tpp_hw_pin_setup(p, mode, safe_level);
  if (rc != TPP_LINK_OK) {
    if (row.drives()) {
      safe(row);  // it still drives: it keeps its row, so that everything that makes
                  // outputs safe reaches it
    } else {
      row = Row{};
    }
    return OfHw(rc);
  }
  if (row.drives() && row.use == Use::Pwm) {
    (void)tpp_hw_pwm_stop(
        p);  // the pad has left the PWM: another pin can have the channel
  }
  row = Row{};
  row.pin = static_cast<std::int8_t>(pin);
  row.safe = safe_level;
  row.level = safe_level;
  return {};
}

Ending PinDesk::setup(std::int32_t pin, tpp_hw_pin_mode mode, std::uint8_t safe) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  Row* row = place(pin);
  if (row == nullptr) {
    return kNoRoom;
  }
  if (const Ending e = change(*row, pin, mode, safe); !e.ok()) {
    return e;
  }
  if (mode == TPP_HW_PIN_OUTPUT || mode == TPP_HW_PIN_OUTPUT_OPEN_DRAIN) {
    row->use = Use::Output;
  }
  RememberPin(static_cast<std::uint32_t>(pin), row->drives(),
              safe);  // before a write can drive it away from its safe level: a crash
                      // must not leave it there
  return {};
}

Ending PinDesk::write(std::int32_t pin, std::int32_t level, std::uint64_t hold_ms,
                      std::uint64_t now) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  Row* row = find(pin);
  if (row == nullptr) {
    return kNotSetUp;
  }
  if (row->use != Use::Output) {
    return {code::kFailedPrecondition,
            row->use == Use::Pwm ? "the pin is a PWM output" : "the pin is an input"};
  }
  const Ending done = OfHw(tpp_hw_pin_write(static_cast<std::uint32_t>(pin), level));
  if (!done.ok()) {
    return done;
  }
  row->level = static_cast<std::uint16_t>(level);
  row->until =
      row->level == row->safe || hold_ms == kUntilNextWrite ? UINT64_MAX : now + hold_ms;
  return {};
}

Ending PinDesk::read(std::int32_t pin, std::int32_t& level) const {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  const Row* row = find(pin);
  if (row == nullptr) {
    return kNotSetUp;
  }
  if (row->use == Use::Analog || row->use == Use::Pwm) {
    return {code::kFailedPrecondition, "not a digital pin"};
  }
  return OfHw(tpp_hw_pin_read(static_cast<std::uint32_t>(pin), &level));
}

Ending PinDesk::watch(std::int32_t pin, bool on, std::uint32_t what, tpp_hw_post_fn post,
                      void* ctx) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) {
    return may;
  }
  Row* row = find(pin);
  if (row == nullptr) {
    return kNotSetUp;
  }
  if (row->use != Use::Input) {
    return {code::kFailedPrecondition,
            row->use == Use::Analog ? "the pin is analog" : "the pin is an output"};
  }
  const auto p = static_cast<std::uint32_t>(pin);
  const std::int32_t rc = on ? tpp_hw_pin_watch(p, TPP_HW_EDGE_BOTH, what | p, post, ctx)
                             : tpp_hw_pin_watch(p, TPP_HW_EDGE_NONE, 0, nullptr, nullptr);
  if (rc == TPP_LINK_OK) {
    row->watched = on;
  }
  return OfHw(rc);
}

bool PinDesk::watched(std::int32_t pin) const {
  const Row* row = find(pin);
  return row != nullptr && row->watched;
}

void PinDesk::safe(Row& row) {
  row.until = UINT64_MAX;
  const auto p = static_cast<std::uint32_t>(static_cast<std::uint8_t>(row.pin));
  const std::int32_t rc = row.use == Use::Pwm ? tpp_hw_pwm_write(p, row.home())
                                              : tpp_hw_pin_write(p, row.safe);
  if (rc == TPP_LINK_OK) {
    row.level = row.home();
  }
}

std::uint32_t PinDesk::expire(std::uint64_t now) {
  std::uint32_t n = 0;
  for (Row& r : rows_) {
    if (!r.drives() || r.until > now) {
      continue;
    }
    safe(r);
    ++n;
  }
  return n;
}

void PinDesk::make_safe() {
  for (Row& r : rows_) {
    if (r.drives()) {
      safe(r);
    }
  }
}

bool PinDesk::away_from_safe() const {
  for (const Row& r : rows_) {
    if (r.drives() && r.level != r.home()) {
      return true;
    }
  }
  return false;
}

std::uint64_t PinDesk::next() const {
  std::uint64_t next = UINT64_MAX;
  for (const Row& r : rows_) {
    next = r.pin >= 0 && r.until < next ? r.until : next;
  }
  return next;
}

}  // namespace tpp::fw
