// runner_claim.cpp: the state Unclaimed inside the runner: when it is entered and left, and the held button that gives up the claim.
#include <algorithm>

#include "tpp/firmware/runner.hpp"

namespace tpp::fw {

void Runner::enter_link_wait(std::uint64_t now) {
  if (life_.state() == Life::Check && gate_ != nullptr && !gate_->claimed()) {
    go(Life::Unclaimed);  // the outputs stay as Boot left them, and the application does not start
    return;
  }
  go(Life::LinkWait);
  start_(now);
}

std::uint64_t Runner::service_claim(std::uint64_t now) {
  if (gate_ == nullptr) return UINT64_MAX;
  if (life_.state() == Life::Unclaimed) {
    if (!gate_->claimed()) return UINT64_MAX;
    for (std::size_t i = 0; i < nwatches_; ++i) (void)watches_[i].button->settle();  // what the buttons did before the claim is no event
    enter_link_wait(now);
    if (session_) {  // the host that claimed is still there
      go(Life::Running);
      up_(now);
    }
    return now;  // the application may have something to send
  }
  if (now >= gate_->due()) {
    for (std::size_t i = 0; i < nwatches_; ++i) {  // look at the pin: the release may have been lost
      if (watches_[i].button->pin() == gate_->button().pin()) settled(i);
    }
    if (now >= gate_->due() && gate_->give_up()) (void)restart(now);  // Boot, Check, Unclaimed: a clean start, not an application half stopped
  }
  return gate_->due();
}

}  // namespace tpp::fw
