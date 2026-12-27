// pin_desk.cpp: the pin commands over tpp/hw.h, each after the pin rules.
#include "tpp/firmware/pin_desk.hpp"

#include "tpp/firmware/pin_memory.hpp"

namespace tpp::fw {
namespace {
constexpr Ending kNotSetUp{code::kFailedPrecondition, "set the pin up first"};  ///< The pin has no row.

/// What a refused pin is told; OK for a pin that a command may use.
Ending Verdict(PinVerdict verdict) {
  switch (verdict) {
    case PinVerdict::Allowed: return {};
    case PinVerdict::NoSuchPin: return {code::kOutOfRange, "no such pin"};
    case PinVerdict::Board: return {code::kPermissionDenied, "the board needs this pin"};
    case PinVerdict::Wired: return {code::kPermissionDenied, "the pin has a part"};
    case PinVerdict::Closed: return {code::kPermissionDenied, "pins are not open"};
  }
  return {code::kInternal, "internal"};
}
/// What a code of the hw means for the one who asked.
Ending OfHw(std::int32_t rc) {
  switch (rc) {
    case TPP_LINK_OK: return {};
    case TPP_LINK_E_UNSUPPORTED: return {code::kUnimplemented, "the chip cannot do it"};
    case TPP_LINK_E_INVALID_ARGUMENT: return {code::kInvalidArgument, "the chip refused it"};
    default: return {code::kInternal, "the pin failed"};
  }
}
}  // namespace

const PinDesk::Row* PinDesk::find(std::int32_t pin) const {
  for (const Row& r : rows_) {
    if (r.pin >= 0 && r.pin == pin) return &r;
  }
  return nullptr;
}

Ending PinDesk::setup(std::int32_t pin, tpp_hw_pin_mode mode, std::uint8_t safe) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) return may;
  Row* row = find(pin);
  for (Row& r : rows_) {
    if (row == nullptr && r.pin < 0) row = &r;
  }
  if (row == nullptr) return {code::kResourceExhausted, "too many pins set up"};
  const auto p = static_cast<std::uint32_t>(pin);
  if (row->watched) (void)tpp_hw_pin_watch(p, TPP_HW_EDGE_NONE, 0, nullptr, nullptr);
  const std::int32_t rc = tpp_hw_pin_setup(p, mode, safe);
  *row = Row{};  // a setup that failed leaves the pin not set up
  if (rc != TPP_LINK_OK) return OfHw(rc);
  row->pin = static_cast<std::int8_t>(pin);
  row->output = mode == TPP_HW_PIN_OUTPUT || mode == TPP_HW_PIN_OUTPUT_OPEN_DRAIN;
  row->safe = row->level = safe;
  RememberPin(p, row->output, safe);  // before a write can drive it away from its safe level: a crash must not leave it there
  return {};
}

Ending PinDesk::write(std::int32_t pin, std::int32_t level, std::uint64_t hold_ms, std::uint64_t now) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) return may;
  Row* row = find(pin);
  if (row == nullptr) return kNotSetUp;
  if (!row->output) return {code::kFailedPrecondition, "the pin is an input"};
  const Ending done = OfHw(tpp_hw_pin_write(static_cast<std::uint32_t>(pin), level));
  if (!done.ok()) return done;
  row->level = static_cast<std::uint8_t>(level);
  row->until = row->level == row->safe || hold_ms == kUntilNextWrite ? UINT64_MAX : now + hold_ms;
  return {};
}

Ending PinDesk::read(std::int32_t pin, std::int32_t& level) const {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) return may;
  if (find(pin) == nullptr) return kNotSetUp;
  return OfHw(tpp_hw_pin_read(static_cast<std::uint32_t>(pin), &level));
}

Ending PinDesk::watch(std::int32_t pin, bool on, std::uint32_t what, tpp_hw_post_fn post, void* ctx) {
  const Ending may = Verdict(rules_.check(pin));
  if (!may.ok()) return may;
  Row* row = find(pin);
  if (row == nullptr) return kNotSetUp;
  if (row->output) return {code::kFailedPrecondition, "the pin is an output"};
  const auto p = static_cast<std::uint32_t>(pin);
  const std::int32_t rc = on ? tpp_hw_pin_watch(p, TPP_HW_EDGE_BOTH, what | p, post, ctx) : tpp_hw_pin_watch(p, TPP_HW_EDGE_NONE, 0, nullptr, nullptr);
  if (rc == TPP_LINK_OK) row->watched = on;
  return OfHw(rc);
}

bool PinDesk::watched(std::int32_t pin) const {
  const Row* row = find(pin);
  return row != nullptr && row->watched;
}

void PinDesk::safe(Row& row) {
  row.until = UINT64_MAX;
  if (tpp_hw_pin_write(static_cast<std::uint32_t>(row.pin), row.safe) == TPP_LINK_OK) row.level = row.safe;
}

std::uint32_t PinDesk::expire(std::uint64_t now) {
  std::uint32_t n = 0;
  for (Row& r : rows_) {
    if (r.pin < 0 || !r.output || r.until > now) continue;
    safe(r);
    ++n;
  }
  return n;
}

void PinDesk::make_safe() {
  for (Row& r : rows_) {
    if (r.pin >= 0 && r.output) safe(r);
  }
}

bool PinDesk::away_from_safe() const {
  for (const Row& r : rows_) {
    if (r.pin >= 0 && r.output && r.level != r.safe) return true;
  }
  return false;
}

std::uint64_t PinDesk::next() const {
  std::uint64_t next = UINT64_MAX;
  for (const Row& r : rows_) next = r.pin >= 0 && r.until < next ? r.until : next;
  return next;
}

}  // namespace tpp::fw
