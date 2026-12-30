// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/device/src/device_service.cpp device_service.cpp: the standard service
 * on the runner: binding, the rounds, and what keeps the pins that commands drove safe.
 * @ingroup fw_device */
#include "tpp/firmware/device_service.hpp"

#include <algorithm>

namespace tpp::fw {

DeviceService::DeviceService(const DeviceInfo& info) : info_(info) {
  desk_.set_rules(PinRules(info.pins, info.wiring, info.pins_open));
}

link::Status DeviceService::bind(link::Connection conn, Runner& runner, Reach reach) {
  runner_ = &runner;
  conn_ = conn;
  reach_ = reach;
  service_.emplace(
      firmware::v1::link::Device::Use(conn, firmware::v1::link::Device::Codecs{}));
  link::Status st = service_->status();
  if (st) {
    st = service_->ExecuteCommand().Serve(
        [this](const Request& in, link::Reply<Response> reply) -> link::Status {
          return execute(in, reply);
        });
  }
  if (st) {
    runner.listen(*this);
  }
  if (st && runner.life() != Life::Boot) {
    count_start();  // now, not in the first round: a crash before that round must count
                    // too
  }
  return st;
}

void DeviceService::count_start() {
  if (counted_) {
    return;
  }
  counted_ = true;
  counts_.boot(runner_->boot_info());
  kept_.boot(runner_->boot_info());
  for (std::uint32_t i = 0; i < kept_.found();
       ++i) {  // the lines of the starts before, then from now on each new one is kept
               // too
    const LogEntry e = kept_.line(i);
    if (e.has_value) {
      log.add(e.level, e.text, e.value);
    } else {
      log.add(e.level, e.text);
    }
  }
  log.keep_in(&kept_);
}

void DeviceService::begin(std::uint64_t now) {
  began_ = true;
  began_at_ = now;
  count_start();
  log.add(LogLevel::Info, "started, reset reason",
          static_cast<std::int32_t>(runner_->boot_info().reason));
  if (runner_->life() == Life::Safe) {
    log.add(LogLevel::Error, "safe mode after crashes",
            static_cast<std::int32_t>(runner_->boot_info().crashes));
  }
}

void DeviceService::link_event(const link::Event& event) {
  if (event.code == link::Ev::Open) {
    open_ = true;
    safe_at_ = UINT64_MAX;
    retry_at_ = UINT64_MAX;
    log.add(LogLevel::Info, "link open");
  } else if (event.code == link::Ev::Lost) {
    open_ = false;
    counts_.link_lost();
    log.add(LogLevel::Warn, "link lost");
    safe_at_ = runner_->now() + runner_->options().safe_after_ms;
  } else if (event.code == link::Ev::CanSend) {
    retry_at_ = UINT64_MAX;
  }
}

void DeviceService::round(std::uint64_t now) {
  if (!began_) {
    begin(now);
  }
  if (!locked_told_ && claim_ != nullptr && claim_->locked()) {
    locked_told_ = true;
    log.add(LogLevel::Error, "owner of newer firmware");
  }
  if (settings_ != nullptr) {
    settings_->clock(
        now);  // gives flash writes back, before a restart notes how many are left
  }
  if (now >= restart_at_) {
    (void)runner_->restart(
        now);  // the pins go safe in stopping(); comes back only on the simulated chip
    return;
  }
  guard(now);
  const std::uint32_t bad = faulty();
  const std::uint32_t fresh = bad & ~parts_told_;
  for (std::size_t i = 0; i < info_.parts.size() && i < 32u; ++i) {
    if ((fresh >> i & 1u) != 0) {
      log.add(LogLevel::Error, info_.parts[i].name,
              info_.parts[i].status(info_.parts[i].part));
    }
  }
  parts_told_ = bad;  // a part that works again and fails again is told again
  parts_waiting_ |= fresh;
  if (const std::uint32_t drops = runner_->dropped_posts(); drops != drops_told_) {
    drops_told_ = drops;
    overload_waiting_ = true;
    log.add(LogLevel::Warn, "posts dropped",
            static_cast<std::int32_t>(std::min<std::uint32_t>(drops, 0x7FFFFFFFu)));
    look_again_ = true;
    look_at_pins();
  } else if (look_again_) {  // once more: older changes that were still in the queue have
                             // come by now
    look_again_ = false;
    look_at_pins();
  }
  look_at_store(now);
  publish(now);
}

void DeviceService::guard(std::uint64_t now) {
  if (const std::uint32_t ended = desk_.expire(now); ended > 0) {
    log.add(LogLevel::Debug, "holds ended", static_cast<std::int32_t>(ended));
  }
  if (now >= safe_at_) {
    safe_at_ = UINT64_MAX;
    if (desk_.away_from_safe()) {
      log.add(LogLevel::Warn, "link lost: pins go safe");
    }
    desk_.make_safe();
  }
  // A peer that is gone says nothing: while a pin is away from its safe level a PING
  // asks, so that Link raises Lost (as the runner does for the wired outputs).
  const std::uint64_t period =
      std::max<std::uint32_t>(runner_->options().safe_after_ms / 2u, 1u);
  if (!open_ || !desk_.away_from_safe()) {
    ping_at_ = UINT64_MAX;
  } else if (ping_at_ == UINT64_MAX) {
    ping_at_ = now + period;
  } else if (now >= ping_at_) {
    ping_at_ = now + period;
    if (!ping_busy_) {
      ping_busy_ = conn_->ping([this](link::Rpc) { ping_busy_ = false; }, now).ok();
    }
  }
}

std::uint64_t DeviceService::next() const {
  const std::uint64_t now = runner_->now();
  if (!began_ || look_again_ || faulty() != parts_told_ ||
      runner_->dropped_posts() != drops_told_) {
    return now;
  }
  const std::uint64_t store_at =
      store_failures() != store_told_ ? std::max(store_quiet_, now) : UINT64_MAX;
  const bool waiting = started_waiting_ || parts_waiting_ != 0 || overload_waiting_ ||
                       store_waiting_ || pins_waiting_ != 0;
  if (open_ && retry_at_ == UINT64_MAX && waiting) {
    return now;  // the session opened, or has room again, after this round: an event must
                 // not wait for the host to speak
  }
  if (open_ && retry_at_ == UINT64_MAX && settings_ != nullptr &&
      settings_->changed() != 0) {
    return now;  // a change that was not told yet
  }
  if (ping_at_ == UINT64_MAX && open_ && desk_.away_from_safe()) {
    return now;  // a handler has just driven a pin: the next round starts the PING
  }
  const std::uint64_t clock_at =
      settings_ != nullptr ? settings_->clock_due() : UINT64_MAX;
  return std::min(
      {clock_at, store_at, desk_.next(), restart_at_, safe_at_, ping_at_, retry_at_});
}

std::uint32_t DeviceService::faulty() const {
  std::uint32_t bits = 0;
  for (std::size_t i = 0; i < info_.parts.size() && i < 32u; ++i) {
    if (info_.parts[i].status(info_.parts[i].part) != 0) {
      bits |= std::uint32_t{1} << i;
    }
  }
  return bits;
}

}  // namespace tpp::fw
