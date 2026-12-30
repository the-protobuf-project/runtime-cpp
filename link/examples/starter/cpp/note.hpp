// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/note.hpp Note: something the device of the starter did
 * (device.hpp), for the application to print or count. @ingroup link_examples */
#ifndef STARTER_CPP_NOTE_HPP_
#define STARTER_CPP_NOTE_HPP_

#include <cstdint>

namespace starter {

/// Something the device did, for the application to print or count.
struct Note {
  /// The kinds of Note; a and b are what each says.
  enum class Kind : std::uint8_t {
    Published = 1,  ///< A reading went out: a is its number (from 0), b its value.
    /// ConfigureReporting served: a is the interval asked for in ms, b the one in use
    /// (the same: the device never changes a value).
    Configured,
    /// ConfigureReporting answered InvalidArgument: a is the interval asked for in ms.
    ConfigureRefused,
    /// ReplayReadings accepted: a is the count asked for, b the number of readings that
    /// will be sent.
    ReplayStarted,
    /// ReplayReadings answered InvalidArgument: a is the count asked for.
    ReplayRefused,
    /// Every reading was sent and the call ended with Ok: a is the number of readings.
    ReplayFinished,
    /// The call ended without the device: a is the status (the number of tpp::link::Rpc).
    ReplayEnded,
  };
  Kind kind = Kind::Published;  ///< Which note.
  std::int64_t a = 0;           ///< What the kind says.
  std::int64_t b = 0;           ///< What the kind says.
};

}  // namespace starter

#endif  // STARTER_CPP_NOTE_HPP_
