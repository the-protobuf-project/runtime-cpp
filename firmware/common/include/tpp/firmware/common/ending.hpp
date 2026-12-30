// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/common/include/tpp/firmware/common/ending.hpp ending.hpp: how a command from outside ended, in the words of google.rpc.Code. The pin desk and the settings answer with it. @ingroup fw_common */
#ifndef TPP_FIRMWARE_ENDING_HPP_
#define TPP_FIRMWARE_ENDING_HPP_

#include <cstdint>

namespace tpp::fw {

/// How a command ended: a number of google.rpc.Code and, when it is not 0, a reason of at most 24 bytes for a person.
struct Ending {
  std::uint8_t code = 0;  ///< 0 is OK.
  const char* text = "";  ///< Why not, a constant of the program.
  /// True when the command did its job. @return true when the command did its job
  constexpr bool ok() const {
    return code == 0;
  }
};

/// The numbers of google.rpc.Code that the commands use.
namespace code {
inline constexpr std::uint8_t kInvalidArgument = 3;     ///< The command makes no sense.
inline constexpr std::uint8_t kNotFound = 5;            ///< No setting has that number.
inline constexpr std::uint8_t kPermissionDenied = 7;    ///< The pin, or the way the command came, is not allowed.
inline constexpr std::uint8_t kResourceExhausted = 8;   ///< No room for one more pin, no PWM channel, a full store, or too many writes.
inline constexpr std::uint8_t kFailedPrecondition = 9;  ///< The pin is not set up for that.
inline constexpr std::uint8_t kOutOfRange = 11;         ///< The number is outside its range.
inline constexpr std::uint8_t kUnimplemented = 12;      ///< The device cannot do it, or not in this state.
inline constexpr std::uint8_t kInternal = 13;           ///< The hardware failed.
inline constexpr std::uint8_t kUnavailable = 14;        ///< Something else uses it now: ask again.
inline constexpr std::uint8_t kDataLoss = 15;           ///< A stored value is damaged: its default holds.
}  // namespace code

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_ENDING_HPP_
