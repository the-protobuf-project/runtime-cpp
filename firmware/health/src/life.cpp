// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/src/life.cpp life.cpp: the moves of the life machine.
 * @ingroup fw_health */
#include "tpp/firmware/health/life.hpp"

namespace tpp::fw {

const char* LifeName(Life state) {
  switch (state) {
    case Life::Boot:
      return "Boot";
    case Life::Check:
      return "Check";
    case Life::Unclaimed:
      return "Unclaimed";
    case Life::LinkWait:
      return "LinkWait";
    case Life::Running:
      return "Running";
    case Life::LinkLost:
      return "LinkLost";
    case Life::Safe:
      return "Safe";
  }
  return "?";
}

bool CanMove(Life from, Life to) {
  if (from == to) {
    return false;
  }
  if (to == Life::Boot) {
    return true;  // a restart, from anywhere
  }
  switch (from) {
    case Life::Boot:
      return to == Life::Check || to == Life::Safe;
    case Life::Check:
      return to == Life::Unclaimed || to == Life::LinkWait || to == Life::Safe;
    case Life::Unclaimed:
      return to == Life::LinkWait;
    case Life::LinkWait:
      return to == Life::Running;
    case Life::Running:
      return to == Life::LinkLost;
    case Life::LinkLost:
      return to == Life::Running;
    case Life::Safe:
      return false;
  }
  return false;
}

link::Status LifeMachine::move(Life to) {
  if (!CanMove(state_, to)) {
    return link::Status::BadState;
  }
  history_[count_ % kHistory] = Move{state_, to};
  count_ += 1;
  state_ = to;
  return link::Status();
}

Move LifeMachine::move_at(std::uint32_t i) const {
  if (i >= count_ || count_ - i > kHistory) {
    return Move{};
  }
  return history_[i % kHistory];
}

}  // namespace tpp::fw
