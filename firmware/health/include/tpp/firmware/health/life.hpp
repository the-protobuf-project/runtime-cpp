// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/include/tpp/firmware/health/life.hpp life.hpp: the life states
 * of a device and the moves between them, as one small state machine with no clock and no
 * hw. The runner owns one. @ingroup fw_health */
#ifndef TPP_FIRMWARE_LIFE_HPP_
#define TPP_FIRMWARE_LIFE_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/link.hpp"

namespace tpp::fw {

/// The life states. The numbers are the ones of the health byte of the design (Updating
/// is 6: a later build), so they never change.
enum class Life : std::uint8_t {
  /// The first act: every output goes to its safe level, the reset reason and the crash
  /// count are read.
  Boot = 0,
  /// The parts are started; the application's started() runs when Check ends.
  Check = 1,
  /// Only with the claim (claim.hpp) and only without an owner: outputs safe, the
  /// application not started, only the claim is served.
  Unclaimed = 2,
  /// Waiting for a peer. The application runs; outputs that need the link stay safe.
  LinkWait = 3,
  Running = 4,  ///< The session is open: the application serves commands.
  /// The session was lost: the application runs, and after safe_after the outputs that
  /// need the link are safe.
  LinkLost = 5,
  /// The crash loop: every output safe, the application and the parts not started, the
  /// link still answers.
  Safe = 7,
};

/// The name of a state, for logs and tests ("Boot", "Check", "Unclaimed", "LinkWait",
/// "Running", "LinkLost", "Safe"); "?" for a number that is no state. @param state the
/// state @return the name, or "?"
const char* LifeName(Life state);

/// True in the states in which the application runs: from started() on, with a link or
/// without one. @param state the state @return true in the states in which the
/// application runs
constexpr bool AppRuns(Life state) {
  return state == Life::LinkWait || state == Life::Running || state == Life::LinkLost;
}

/// True when the design has a move from one state to another: Boot to Check or Safe,
/// Check to Unclaimed, LinkWait or Safe, Unclaimed to LinkWait, LinkWait to Running,
/// Running to LinkLost, LinkLost to Running, and from every state to Boot (a restart).
/// Nothing else, and no move to the same state. @param from the state now @param to the
/// state to move to @return true when the design has that move
bool CanMove(Life from, Life to);

/// One move that was made.
struct Move {
  Life from = Life::Boot;  ///< The state it left.
  Life to = Life::Boot;    ///< The state it entered.
};

/// The state of the device and the last moves. No heap, no clock.
class LifeMachine {
 public:
  static constexpr std::size_t kHistory = 16;  ///< Moves that are kept.

  /// The state now; Boot before the first move. @return the state now
  Life state() const {
    return state_;
  }
  /// Moves to another state: Ok, or BadState when CanMove says no (the state stays).
  /// @param to the state to move to @return Ok, or BadState when CanMove says no
  link::Status move(Life to);
  /// How many moves were made since the machine was made, also those past kHistory.
  /// @return how many moves were made since the machine was made, also those past
  /// kHistory
  std::uint32_t moves() const {
    return count_;
  }
  /// The i-th move from the start (i below moves() and at most kHistory from the last
  /// one); a zero Move for any other i. @param i the number of the move from the start
  /// @return the move, or a zero Move
  Move move_at(std::uint32_t i) const;

 private:
  Life state_ = Life::Boot;   ///< The state now.
  std::uint32_t count_ = 0;   ///< Moves made.
  Move history_[kHistory]{};  ///< The last moves, as a ring.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_LIFE_HPP_
