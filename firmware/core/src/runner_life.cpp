// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/runner_life.cpp runner_life.cpp: the life of the device inside
 * the runner: Boot (outputs first), Check, the moves on Link's events, the safe levels
 * and the deadlines. @ingroup fw_core */
#include <algorithm>

#include "tpp/firmware/pins/pin_memory.hpp"
#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

void Runner::go(Life to) {
  if (life_.move(to).ok()) {
    crash_.note(to);
  }
}

int32_t Runner::drive_safe(bool all, bool setup) {
  int32_t first = TPP_LINK_OK;
  for (const Wire& w : wiring_) {
    if (w.role != Role::Output || (!all && !w.needs_link)) {
      continue;
    }
    const int32_t rc = setup ? tpp_hw_pin_setup(w.pin, TPP_HW_PIN_OUTPUT, w.safe)
                             : tpp_hw_pin_write(w.pin, w.safe);
    first = first == TPP_LINK_OK ? rc : first;
  }
  for (std::size_t i = 0; i < nparts_;
       ++i) {  // the parts whose safe state is more than a level
    if (!all && !parts_[i]->needs_link()) {
      continue;
    }
    const int32_t rc = parts_[i]->make_safe();
    first = first == TPP_LINK_OK ? rc : first;
  }
  return first;
}

bool Runner::away_from_safe() const {
  for (const Wire& w : wiring_) {
    int32_t level = 0;
    if (w.role == Role::Output && w.needs_link &&
        tpp_hw_pin_read(w.pin, &level) == TPP_LINK_OK && level != w.safe) {
      return true;
    }
  }
  for (std::size_t i = 0; i < nparts_; ++i) {
    if (parts_[i]->away_from_safe()) {
      return true;
    }
  }
  return false;
}

link::Status Runner::boot(std::uint64_t now) {
  if (booted_) {
    return link::Status::BadState;
  }
  now_ = now;
  DriveRememberedPins(
      wiring_);  // before anything else: a crash may have left a commanded pin driven
  const int32_t first = drive_safe(
      true, true);  // and the outputs of the wiring: the pins are safe from here on
  tpp_hw_reset reason = TPP_HW_RESET_UNKNOWN;
  if (tpp_hw_reset_reason(&reason) != TPP_LINK_OK) {
    reason = TPP_HW_RESET_UNKNOWN;
  }
  boot_info_ = crash_.boot(reason);
  booted_ = true;
  go(boot_info_.loop ? Life::Safe : Life::Check);
  if (boot_info_.loop) {
    retry_at_ = now + opt_.safe_retry_ms;
  }
  return link::Status::from_c(first);
}

link::Status Runner::start(std::uint64_t now) {
  int32_t first = TPP_LINK_OK;
  if (!booted_) {
    first = boot(now).value();
  }
  now_ = now;
  if (life_.state() == Life::Safe) {
    return link::Status::from_c(first);  // the application and the parts are not started
  }
  if (life_.state() != Life::Check) {
    return link::Status::BadState;
  }
  for (std::size_t i = 0; i < nparts_; ++i) {
    const int32_t rc = parts_[i]->start();
    first = first == TPP_LINK_OK ? rc : first;
  }
  bool watched =
      gate_ ==
      nullptr;  // the claim needs its button watched; the application may do that already
  for (std::size_t i = 0; i < nwatches_; ++i) {
    watched = watched || watches_[i].button->pin() == gate_->button().pin();
  }
  if (!watched && !watch(gate_->button(), Hook<bool>()).ok() && first == TPP_LINK_OK) {
    first = TPP_LINK_E_WOULD_BLOCK;
  }
  for (std::size_t i = 0; i < nwatches_; ++i) {
    const int32_t rc =
        tpp_hw_pin_watch(watches_[i].button->pin(), TPP_HW_EDGE_BOTH,
                         static_cast<std::uint32_t>(i), &Runner::post_c, this);
    first = first == TPP_LINK_OK ? rc : first;
  }
  if (boot_info_.crashes > 0) {
    healthy_at_ = now + opt_.healthy_ms;
  }
  enter_link_wait(now);
  return link::Status::from_c(first);
}

link::Status Runner::restart(std::uint64_t now) {
  now_ = now;
  if (life_.state() == Life::Safe) {
    crash_.allow_one_more();  // the one more try of Safe
  }
  if (listener_ != nullptr) {
    listener_->stopping();
  }
  (void)drive_safe(true, false);
  go(Life::Boot);
  restarting_ = true;
  return link::Status::from_c(tpp_hw_restart());
}

void Runner::enter_running() {
  safe_at_ = UINT64_MAX;
  go(Life::Running);
  up_(now_);
}

void Runner::link_event(const link::Event& event) {
  const Life life = life_.state();
  if (event.code == link::Ev::Open) {
    session_ = true;
  }
  if (event.code == link::Ev::Lost) {
    session_ = false;
  }
  if (event.code == link::Ev::Open &&
      (life == Life::LinkWait || life == Life::LinkLost)) {
    enter_running();
  } else if (event.code == link::Ev::Lost && life == Life::Running) {
    go(Life::LinkLost);
    safe_at_ = now_ + opt_.safe_after_ms;
    ping_at_ = UINT64_MAX;
    lost_(now_);
  }
}

void Runner::service_deadlines(std::uint64_t now) {
  if (now >= healthy_at_) {
    healthy_at_ = UINT64_MAX;
    crash_.healthy();
  }
  if (now >= safe_at_) {  // the link has been lost for safe_after: outputs that need it
                          // go safe and stay there until commanded again
    safe_at_ = UINT64_MAX;
    (void)drive_safe(false, false);
  }
  if (now >= retry_at_) {
    retry_at_ = UINT64_MAX;
    (void)restart(now);
  }
}

std::uint64_t Runner::service_ping(std::uint64_t now) {
  // With no link, an output that needs one may be switched on by the application, but
  // never for longer than safe_after.
  const bool no_link = life_.state() == Life::LinkLost || life_.state() == Life::LinkWait;
  if (no_link && safe_at_ == UINT64_MAX && away_from_safe()) {
    safe_at_ = now + opt_.safe_after_ms;
  }
  const std::uint64_t period = std::max<std::uint32_t>(opt_.safe_after_ms / 2u, 1u);
  if (life_.state() != Life::Running || !(check_peer_ || away_from_safe())) {
    ping_at_ = UINT64_MAX;
    return UINT64_MAX;
  }
  if (ping_at_ == UINT64_MAX) {
    ping_at_ = now + period;
  }
  if (now < ping_at_) {
    return UINT64_MAX;
  }
  ping_at_ = now + period;
  if (ping_busy_ || !conn_.open()) {
    return UINT64_MAX;
  }
  ping_busy_ = conn_->ping([this](link::Rpc) { ping_busy_ = false; }, now)
                   .ok();  // Link raises Lost when its retries run out
  return conn_.pump(now);  // the PING leaves now
}

std::uint64_t Runner::next_deadline() const {
  return std::min({healthy_at_, safe_at_, ping_at_, retry_at_});
}

}  // namespace tpp::fw
