// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/ramp.hpp The temperature source of both programs of
 * the starter: a deterministic ramp, so that a test knows every reading. The same values
 * as ../ramp.c. @ingroup link_examples */
#ifndef STARTER_CPP_RAMP_HPP_
#define STARTER_CPP_RAMP_HPP_

#include <cstdint>

namespace starter {

/// A ramp from 10.00 degrees upward in steps of 0.01, up to 149.99 (inside the bound of
/// the proto, 150.00), then 10.00 again. Zero is the start state.
class Ramp {
 public:
  /// The lowest value, in hundredths of a degree Celsius.
  static constexpr std::int32_t kBase = 1000;
  /// The number of values before the ramp starts again at kBase.
  static constexpr std::uint32_t kSpan = 14000;
  /// The next reading of the ramp, in hundredths of a degree.
  std::int32_t Next() {
    return kBase + static_cast<std::int32_t>(n_++ % kSpan);
  }
  /// Next as a function of the form that Device::Hooks takes; user is a Ramp.
  static std::int32_t Read(void* user) {
    return static_cast<Ramp*>(user)->Next();
  }

 private:
  std::uint32_t n_ = 0;  ///< How many readings the ramp has given.
};

}  // namespace starter

#endif  // STARTER_CPP_RAMP_HPP_
