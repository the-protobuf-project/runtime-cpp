// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/runner.cpp runner.cpp: the round of the runner (alarms, pump,
 * the one wait) and the setup calls. The posted records and the watched buttons are in
 * runner_records.cpp, the life of the device in runner_life.cpp. @ingroup fw_core */
#include <algorithm>

#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

static_assert(Holds::kMax >= Runner::kMaxParts, "every part must have its hold time");

Runner::Runner(const RunnerOptions& options) : RunnerState(options) {
  signal_ok_ = tpp_os_signal_init(&signal_) == TPP_LINK_OK;
  queue_ok_ = tpp_link_handover_init(&queue_, queue_mem_, sizeof queue_mem_, kPostSlots,
                                     sizeof(Record)) == TPP_LINK_OK;
}

Runner::~Runner() {
  tpp_os_signal_deinit(&signal_);
}

link::Status Runner::wire(std::span<const Wire> wiring) {
  wiring_ = wiring;  // also a table that is refused: boot() still puts its outputs safe
  return WiringValid(wiring) ? link::Status()
                             : link::Status(link::Status::InvalidArgument);
}

link::Status Runner::add(Part& part) {
  if (nparts_ >= kMaxParts) {
    return link::Status::WouldBlock;
  }
  parts_[nparts_++] = &part;
  return link::Status();
}

link::Status Runner::attach(link::Connection conn) {
  if (!conn.open()) {
    return link::Status::BadState;
  }
  if (session_) {
    tell(link::Event{link::Ev::Lost, 0});  // the session of the connection before
  }
  conn_ = conn;
  return conn->on_event([this](const link::Event& event) { tell(event); });
}

void Runner::tell(const link::Event& event) {
  link_event(event);
  if (listener_ != nullptr) {
    listener_->link_event(event);
  }
}

void Runner::check_link() {
  if (session_ && !conn_.open()) {
    tell(link::Event{link::Ev::Lost,
                     0});  // Link has no reason code for a close of our own side
  }
}

void Runner::feed() {
  (void)tpp_hw_watchdog_feed();
}

std::uint64_t Runner::run_due(std::uint64_t now) {
  if (restarting_) {
    return UINT64_MAX;
  }
  gap_ = now > now_ ? now - now_ : 0;
  now_ = now;
  rounds_.fetch_add(1, std::memory_order_relaxed);
  const bool wd = booted_ && tpp_hw_watchdog_start(opt_.watchdog_ms) ==
                                 TPP_LINK_OK;  // armed for this pass only
  check_link();
  take_records();
  feed();
  service_deadlines(now);
  (void)holds_.serve({parts_, nparts_},
                     now);  // before the application runs: what it does next cannot
                            // stretch a hold time that is over
  if (app_runs()) {
    alarms_.run(now);
  }
  if (listener_ != nullptr) {
    listener_->round(now);
  }
  feed();
  std::uint64_t next = conn_.pump(now);
  next = std::min(next, service_ping(now));
  next = std::min(next, service_claim(now));
  if (!restarting_) {
    next = std::min(next,
                    holds_.serve({parts_, nparts_},
                                 now));  // what an alarm or a handler wrote in this round
  }
  if (wd && tpp_hw_watchdog_start(0) == TPP_LINK_E_UNSUPPORTED) {
    wd_stuck_ = true;  // it cannot be stopped: never wait long
  }
  next = std::min({next, app_runs() ? alarms_.next() : UINT64_MAX, next_deadline()});
  if (listener_ != nullptr) {
    next = std::min(next, listener_->next());
  }
  if (wd_stuck_) {
    next = std::min<std::uint64_t>(next, now + opt_.watchdog_ms / 2u);
  }
  const bool closed = session_ && !conn_.open();  // a handler or an alarm closed the link
                                                  // in this round: the next one says so
  return closed || taken_ < posted_.load(std::memory_order_acquire) ? now : next;
}

void Runner::run() {
  if (!signal_ok_) {
    return;  // the OS refused the signal: nothing can sleep
  }
  while (!stop_.load(std::memory_order_acquire) && !restarting_) {
    const std::uint64_t now = tpp_os_now_ms();
    const std::uint64_t next = run_due(now);
    if (stop_.load(std::memory_order_acquire) || restarting_) {
      break;
    }
    if (taken_ < posted_.load(std::memory_order_acquire)) {
      continue;
    }
    // Link's wait cannot be woken by a post, so while records may come it is cut short;
    // the signal is woken by a post.
    const std::uint64_t until =
        posts_expected_ ? std::min<std::uint64_t>(next, now + opt_.latency_ms) : next;
    if (!conn_.wait(until).ok()) {
      tpp_os_signal_wait(&signal_,
                         next);  // Unsupported (memory) or closed: sleep on the signal
    }
  }
  stop_.store(false);
}

void Runner::stop() {
  stop_.store(true, std::memory_order_release);
  tpp_os_signal_wake(&signal_);
  (void)
      conn_.wake();  // run() may sleep in the wait of the transport instead, for ever
                     // when nothing is due; Link keeps a wake that comes before the wait
}

}  // namespace tpp::fw
