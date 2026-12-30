// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/core/src/runner.cpp runner.cpp: the round of the runner (records, alarms, pump, the one wait), the post queue and the setup calls. The life of the device is in runner_life.cpp. @ingroup fw_core */
#include <algorithm>

#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

static_assert(Holds::kMax >= Runner::kMaxParts, "every part must have its hold time");

Runner::Runner(const RunnerOptions& options) : opt_(options) {
  signal_ok_ = tpp_os_signal_init(&signal_) == TPP_LINK_OK;
  queue_ok_ = tpp_link_handover_init(&queue_, queue_mem_, sizeof queue_mem_, kPostSlots, sizeof(Record)) == TPP_LINK_OK;
}

Runner::~Runner() {
  tpp_os_signal_deinit(&signal_);
}

link::Status Runner::wire(std::span<const Wire> wiring) {
  wiring_ = wiring;  // also a table that is refused: boot() still puts its outputs safe
  return WiringValid(wiring) ? link::Status() : link::Status(link::Status::InvalidArgument);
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
    tell(link::Event{link::Ev::Lost, 0});  // Link has no reason code for a close of our own side
  }
}

link::Status Runner::watch(Button& button, Hook<bool> hook) {
  if (nwatches_ >= kMaxWatches) {
    return link::Status::WouldBlock;
  }
  watches_[nwatches_++] = ButtonWatch{&button, hook, 0};
  posts_expected_ = true;
  return link::Status();
}

link::Status Runner::put(const Record& record, bool from_isr) {
  if (!queue_ok_) {
    return link::Status::BadState;
  }
  const int32_t rc = tpp_link_handover_put(&queue_, &record, sizeof record);
  if (rc == TPP_LINK_E_WOULD_BLOCK) {
    dropped_.fetch_add(1, std::memory_order_relaxed);
  }
  if (rc != TPP_LINK_OK) {
    return link::Status::from_c(rc);
  }
  posted_.fetch_add(1, std::memory_order_release);
  if (from_isr) {
    tpp_os_signal_wake_from_isr(&signal_);
  } else {
    tpp_os_signal_wake(&signal_);
  }
  return link::Status();
}

int32_t Runner::post_c(void* ctx, std::uint32_t what, std::uint32_t value) {
  return static_cast<Runner*>(ctx)->post_from_isr(Record{kLibraryRecord | what, value}).value();
}

void Runner::take_records() {
  Record r;
  std::uint32_t len = 0;
  while (queue_ok_ && tpp_link_handover_get(&queue_, &r, sizeof r, &len) == TPP_LINK_OK && len == sizeof r) {
    ++taken_;
    if (listener_ != nullptr && (r.what & kLibraryRecord) != 0 && (r.what & kListenerRecord) != 0) {
      listener_->record(r);
    } else if ((r.what & kLibraryRecord) != 0) {
      library_record(r);
    } else if (app_runs()) {
      record_(r);  // the application is not started in Safe or while Unclaimed
    }
  }
  if (const std::uint32_t drops = dropped_posts(); drops != drops_seen_) {  // the newest change of a button may be among them: look at each pin again
    drops_seen_ = drops;
    for (std::size_t i = 0; i < nwatches_; ++i) {
      if (watches_[i].alarm == 0) {
        edge(i);  // one that settles now is looked at anyway, and a queue that stays full must not put it off
      }
    }
  }
}

void Runner::library_record(const Record& record) {
  edge(record.what & 0xFFFFu);
}

void Runner::edge(std::size_t i) {
  if (i >= nwatches_) {
    return;
  }
  ButtonWatch& w = watches_[i];
  if (!app_runs()) {  // no alarm runs, so the pin is looked at after each of its edges, and once more when the hold ends
    if (life_.state() == Life::Unclaimed && gate_->locked() && gate_->button().pin() == w.button->pin()) {
      settled(i);
    }
    return;
  }
  const std::uint64_t at = w.button->edge(now_);
  if (w.alarm != 0) {
    alarms_.cancel(w.alarm);
  }
  const auto id = alarms_.set(at, 0, Hook<std::uint64_t>([this, i](std::uint64_t) { settled(i); }));
  w.alarm = id.ok() ? id.value() : 0;
  if (!id.ok()) {
    settled(i);  // no alarm free: look at the pin at once rather than lose the change
  }
}

void Runner::settled(std::size_t i) {
  ButtonWatch& w = watches_[i];
  w.alarm = 0;
  if (!w.button->settle()) {
    return;
  }
  if (gate_ != nullptr && gate_->button().pin() == w.button->pin()) {
    gate_->pressed(w.button->pressed(), now_);
  }
  if (app_runs()) {
    w.hook(w.button->pressed());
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
  const bool wd = booted_ && tpp_hw_watchdog_start(opt_.watchdog_ms) == TPP_LINK_OK;  // armed for this pass only
  check_link();
  take_records();
  feed();
  service_deadlines(now);
  (void)holds_.serve({parts_, nparts_}, now);  // before the application runs: what it does next cannot stretch a hold time that is over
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
    next = std::min(next, holds_.serve({parts_, nparts_}, now));  // what an alarm or a handler wrote in this round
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
  const bool closed = session_ && !conn_.open();  // a handler or an alarm closed the link in this round: the next one says so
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
    // Link's wait cannot be woken by a post, so while records may come it is cut short; the signal is woken by a post.
    const std::uint64_t until = posts_expected_ ? std::min<std::uint64_t>(next, now + opt_.latency_ms) : next;
    if (!conn_.wait(until).ok()) {
      tpp_os_signal_wait(&signal_, next);  // Unsupported (memory) or closed: sleep on the signal
    }
  }
  stop_.store(false);
}

void Runner::stop() {
  stop_.store(true, std::memory_order_release);
  tpp_os_signal_wake(&signal_);
  (void)conn_.wake();  // run() may sleep in the wait of the transport instead, for ever when nothing is due; Link keeps a wake that comes before the wait
}

}  // namespace tpp::fw
