// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/fake.cc The fake stack: its task and the central's
 * side. @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/fake.h"

#include <memory>

namespace btfake {

/// The one fake stack of the program.
Stack& Stack::Get() {
  static Stack stack;
  return stack;
}

/// Ends the task and forgets everything: every switch, counter and log back to its start.
void Stack::Reset() {
  {
    const std::lock_guard<std::mutex> lock(m_);
    stop_ = true;
  }
  cv_.notify_all();
  if (task_.joinable()) {
    task_.join();
  }
  const std::lock_guard<std::mutex> lock(m_);
  stop_ = connected_ = subscribed_ = paired_ = open_ = held_sub_ = inline_ = hold_ =
      quiet_ = fail_register_ = fail_start_ = false;
  delay_ms_ = 0;
  att_ = 23;
  fail_rc_ = 0;
  generation_ = 0;
  sink_ = nullptr;
  jobs_.clear();
  outcomes_.clear();
  heard_.clear();
  offered.clear();
  name.clear();
  for (std::atomic<int>* c : {&registers, &binds, &unbinds, &starts, &stops, &notifies,
                              &disconnects, &violations, &refused_posts}) {
    *c = 0;
  }
  encrypted = 0;
  error = 0;
  connected = subscribed = false;
  att = 23;
  epoch = table_changes = post_rc = 0;
  preferred_unit = 0;
  log.clear();
  registered = running = false;
}

/// The task: runs each queued job when it is due, until Reset stops it.
void Stack::Loop() {
  std::unique_lock<std::mutex> lock(m_);
  while (!stop_) {
    if (jobs_.empty()) {
      cv_.wait(lock);
    } else if (jobs_.begin()->first.first > Clock::now()) {
      cv_.wait_until(lock, jobs_.begin()->first.first);
    } else {
      const std::function<void()> job = std::move(jobs_.begin()->second);
      jobs_.erase(jobs_.begin());
      lock.unlock();
      job();
      lock.lock();
    }
  }
}

/// Queues job for the task, delay_ms from now, and starts the task if it is not running.
void Stack::Run(std::function<void()> job, int delay_ms) {
  {
    const std::lock_guard<std::mutex> lock(m_);
    if (!task_.joinable()) {
      task_ = std::thread(&Stack::Loop, this);
    }
    jobs_.emplace(
        std::make_pair(Clock::now() + std::chrono::milliseconds(delay_ms), seq_++),
        std::move(job));
  }
  cv_.notify_all();
}

/// A central connects, from the task: the next generation, CONNECTED posted.
void Stack::Connect() {
  Run([this] {
    const std::lock_guard<std::mutex> lock(m_);
    generation_++;
    connected_ = true;
    subscribed_ = paired_ = open_ = held_sub_ = false;
    att_ = att = 23;
    connected = true;
    subscribed = false;
    epoch++;
    PostLocked(TPP_BT_CONNECTED, generation_, 0, {});
  });
}

/// The ATT MTU becomes mtu, from the task, and MTU is posted.
void Stack::Mtu(int mtu) {
  Run([this, mtu] {
    const std::lock_guard<std::mutex> lock(m_);
    att_ = att = mtu;
    PostLocked(TPP_BT_MTU, generation_, mtu, {});
  });
}

/// The central writes the CCCD, from the task; when encryption is required it is held
/// until Pair.
void Stack::Subscribe(bool on) {
  Run([this, on] {
    const std::lock_guard<std::mutex> lock(m_);
    if (on && encrypted != 0 && !paired_) {
      held_sub_ = true;  // the stack refuses the CCCD write until the link is encrypted
      return;
    }
    subscribed_ = on;
    subscribed = on;
    PostLocked(TPP_BT_SUBSCRIBED, generation_, on ? 1 : 0, {});
  });
}

/// The link is encrypted, from the task; a held subscription is reported now.
void Stack::Pair() {
  Run([this] {
    const std::lock_guard<std::mutex> lock(m_);
    paired_ = true;
    if (!held_sub_) {
      return;
    }
    held_sub_ = false;
    subscribed_ = subscribed = true;
    PostLocked(TPP_BT_SUBSCRIBED, generation_, 1, {});
  });
}

/// The central writes unit to "to device", from the task.
void Stack::Write(const Bytes& unit) {
  Run([this, unit] {
    const std::lock_guard<std::mutex> lock(m_);
    PostLocked(TPP_BT_WRITE, generation_, 0, unit);
  });
}

/// The connection ends with reason, from the task.
void Stack::Drop(int reason) {
  Run([this, reason] {
    const std::lock_guard<std::mutex> lock(m_);
    DropLocked(reason);
  });
}

/// Posts exactly this record, from the task.
void Stack::Raw(int kind, int generation, int value, const Bytes& bytes) {
  Run([this, kind, generation, value, bytes] {
    const std::lock_guard<std::mutex> lock(m_);
    PostLocked(kind, generation, value, bytes);
  });
}

/// Returns when the task has run every job queued before.
void Stack::Flush() {
  auto reached = std::make_shared<std::atomic<bool>>(false);
  Run([reached] { *reached = true; });
  WaitFor([&] { return reached->load(); });
}

/// In hold mode: reports the open notification with value now.
void Stack::Complete(std::int32_t value) {
  const std::lock_guard<std::mutex> lock(m_);
  Finish(value, open_unit_, generation_);
}

/// Takes the oldest notification that the central has not read into unit; false when
/// there is none.
bool Stack::Heard(Bytes* unit) {
  const std::lock_guard<std::mutex> lock(m_);
  if (heard_.empty()) {
    return false;
  }
  *unit = std::move(heard_.front());
  heard_.pop_front();
  return true;
}

/// Waits until done is true or ms have passed; returns done.
bool Stack::WaitFor(const std::function<bool()>& done, int ms) {
  const auto end = Clock::now() + std::chrono::milliseconds(ms);
  while (!done() && Clock::now() < end) {
    std::this_thread::sleep_for(std::chrono::microseconds(200));
  }
  return done();
}

/// The reports of the next notifications, in order.
void Stack::NotifyOutcomes(std::vector<std::int32_t> v) {
  const std::lock_guard<std::mutex> lock(m_);
  outcomes_.assign(v.begin(), v.end());
}

}  // namespace btfake
