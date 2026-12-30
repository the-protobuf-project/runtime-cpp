// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/runner_claim.cpp runner_claim.cpp: the state Unclaimed inside
 * the runner: when it is entered and left, and the held button that gives up the claim.
 * @ingroup fw_core */
#include <algorithm>

#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

void Runner::enter_link_wait(std::uint64_t now) {
  if (life_.state() == Life::Check && gate_ != nullptr && !gate_->claimed()) {
    go(Life::Unclaimed);  // the outputs stay as Boot left them, and the application does
                          // not start
    return;
  }
  go(Life::LinkWait);
  start_(now);
  // The session may be open already: the host that claimed is still there, or it came
  // before start(). Not when started() has closed the link or asked for a restart.
  if (session_ && conn_.open() && life_.state() == Life::LinkWait) {
    enter_running();
  }
}

std::uint64_t Runner::service_claim(std::uint64_t now) {
  if (gate_ == nullptr) {
    return UINT64_MAX;
  }
  const std::uint64_t again = gate_->look(now);
  if (life_.state() == Life::Unclaimed && !gate_->locked()) {
    if (!gate_->claimed()) {
      return again;
    }
    for (std::size_t i = 0; i < nwatches_; ++i) {
      (void)watches_[i]
          .button->settle();  // what the buttons did before the claim is no event
    }
    enter_link_wait(now);
    return now;  // the application may have something to send
  }
  if (gate_->due() != UINT64_MAX && gap_ > kHoldGapMs) {
    gate_->pressed(true,
                   now);  // nobody saw the button for that long: the hold starts again
  }
  if (now >= gate_->due()) {
    for (std::size_t i = 0; i < nwatches_;
         ++i) {  // look at the pin: the release may have been lost
      if (watches_[i].button->pin() == gate_->button().pin()) {
        settled(i);
      }
    }
    if (now >= gate_->due() && gate_->give_up()) {
      (void)restart(
          now);  // Boot, Check, Unclaimed: a clean start, not an application half stopped
    }
  }
  return gate_->due() == UINT64_MAX
             ? again
             : std::min<std::uint64_t>(
                   {again, gate_->due(), now + kHoldGapMs / 2u});  // a hold needs rounds
}

}  // namespace tpp::fw
