// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/runner_records.cpp runner_records.cpp: the posted records
 * inside the runner: the post queue, the records it takes, and the watched buttons that
 * post them. @ingroup fw_core */
#include "tpp/firmware/core/runner.hpp"

namespace tpp::fw {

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
  return static_cast<Runner*>(ctx)
      ->post_from_isr(Record{kLibraryRecord | what, value})
      .value();
}

void Runner::take_records() {
  Record r;
  std::uint32_t len = 0;
  while (queue_ok_ && tpp_link_handover_get(&queue_, &r, sizeof r, &len) == TPP_LINK_OK &&
         len == sizeof r) {
    ++taken_;
    if (listener_ != nullptr && (r.what & kLibraryRecord) != 0 &&
        (r.what & kListenerRecord) != 0) {
      listener_->record(r);
    } else if ((r.what & kLibraryRecord) != 0) {
      library_record(r);
    } else if (app_runs()) {
      record_(r);  // the application is not started in Safe or while Unclaimed
    }
  }
  if (const std::uint32_t drops = dropped_posts();
      drops != drops_seen_) {  // the newest change of a button may be among them: look at
                               // each pin again
    drops_seen_ = drops;
    for (std::size_t i = 0; i < nwatches_; ++i) {
      if (watches_[i].alarm == 0) {
        edge(i);  // one that settles now is looked at anyway, and a queue that stays full
                  // must not put it off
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
  if (!app_runs()) {  // no alarm runs, so the pin is looked at after each of its edges,
                      // and once more when the hold ends
    if (life_.state() == Life::Unclaimed && gate_->locked() &&
        gate_->button().pin() == w.button->pin()) {
      settled(i);
    }
    return;
  }
  const std::uint64_t at = w.button->edge(now_);
  if (w.alarm != 0) {
    alarms_.cancel(w.alarm);
  }
  const auto id =
      alarms_.set(at, 0, Hook<std::uint64_t>([this, i](std::uint64_t) { settled(i); }));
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

}  // namespace tpp::fw
