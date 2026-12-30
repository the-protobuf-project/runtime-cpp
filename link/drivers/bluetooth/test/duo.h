// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/duo.h Two real links over the fake stack: the
 * peripheral is a conn of the binding (connect or use), the central a second Link in the
 * test over a mirror of the stack (what the central's phone sees of it). Both run in the
 * test's thread, in real time; the fake stack posts from its own task.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_BLUETOOTH_TEST_DUO_H_
#define TPP_LINK_BLUETOOTH_TEST_DUO_H_

#include <algorithm>
#include <functional>

#include "link/drivers/bluetooth/test/app.h"
#include "link/drivers/bluetooth/test/rig.h"
#include "link/platforms/os/os.h"

namespace bttest {

/// The central: a link whose transport is the stack seen from the other side. It is up
/// while the stack says the subscription stands, its unit size is ATT_MTU - 3 up to 244
/// (at least 20, 20 at the start of every connection), a unit it sends is one write, what
/// the stack took is what it receives.
class Mirror {
 public:
  /// A central for the app, over the stack.
  explicit Mirror(App& app, Stack& stack)
      : app_(app), stack_(stack), mem_(tpp_link_state_size(&cfg_)) {}
  /// Ends the link of the central.
  ~Mirror() {
    if (app_.link != nullptr) {
      tpp_link_deinit(app_.link);
    }
  }
  /// Builds the link of the central, for units of up to 244.
  void Make() {
    app_.Fill(cfg_, 5000);
    cfg_.mtu = 244;
    mem_ = tpp_test::Block(tpp_link_state_size(&cfg_));
    EXPECT_EQ(tpp_link_init(mem_.data(), mem_.size(), &cfg_, &app_.link), TPP_LINK_OK);
  }
  /// The central's application noticed that nothing answers and starts the session again
  /// (a peripheral that lost its session says nothing).
  void Restart() {
    if (up_) {
      Down(app_.now);
    }
  }
  /// One round of the central at time now: the stack's state to the link, the units in,
  /// the timers, the units out.
  void Step(std::uint64_t now) {
    app_.now = now;
    if (stack_.epoch != epoch_) {
      if (up_) {
        Down(now);
      }
      epoch_ = stack_.epoch;
      unit_ = 20;
    }
    if (up_ && !(stack_.subscribed && stack_.connected)) {
      Down(now);
    }
    const std::uint32_t unit =
        static_cast<std::uint32_t>(std::clamp(stack_.att.load() - 3, 20, 244));
    if (stack_.subscribed && stack_.connected && !up_) {
      tpp_link_set_mtu(app_.link, unit, now);
      unit_ = unit;
      up_ = tpp_link_transport_up(app_.link, app_.first++, now) == TPP_LINK_OK;
    } else if (up_ && unit != unit_) {
      unit_ = unit;
      tpp_link_set_mtu(app_.link, unit, now);
    }
    for (Bytes u; up_ && stack_.Heard(&u);) {
      tpp_link_receive(app_.link, u.data(), static_cast<std::uint32_t>(u.size()), now);
    }
    tpp_link_tick(app_.link, now);
    Bytes out(300);
    std::uint32_t n = 0;
    while (up_ &&
           tpp_link_poll_send(app_.link, out.data(), 300, &n, now) == TPP_LINK_OK &&
           n != 0) {
      stack_.Write(Bytes(out.begin(), out.begin() + n));
    }
  }

 private:
  /// The transport of the central went down.
  void Down(std::uint64_t now) {
    up_ = false;
    tpp_link_transport_down(app_.link, now);
  }
  /// The configuration of the link.
  tpp_link_config cfg_ = tpp_test::Config();
  /// The application.
  App& app_;
  /// The stack.
  Stack& stack_;
  /// The memory of the link.
  tpp_test::Block mem_;
  /// True while the transport is up.
  bool up_ = false;
  /// The connection that was last seen.
  int epoch_ = 0;
  /// The unit size that the link was last given.
  std::uint32_t unit_ = 20;
};

/// The peripheral (connect or use), the central, and the loop that runs both.
class Duo {
 public:
  /// Makes both ends; the peripheral is a conn of the binding made by Open.
  explicit Duo(Stack& stack, Setup s = {}) : fake(stack), rig(s), mirror(central, stack) {
    peripheral.Fill(rig.cfg, 100);
    mirror.Make();
  }
  /// Makes the conn of the peripheral (connect or use) and takes its link.
  std::int32_t Open() {
    const std::int32_t rc = rig.Open();
    peripheral.link = tpp_link_conn_link(&rig.conn);
    return rc;
  }
  /// Steps both until done() or ms of real time have passed; true when done.
  bool Run(const std::function<bool()>& done, int ms = 5000) {
    const std::uint64_t end = tpp_os_now_ms() + static_cast<std::uint64_t>(ms);
    for (std::uint64_t now = tpp_os_now_ms(); now < end && !done();
         now = tpp_os_now_ms()) {
      peripheral.now = now;
      central.now = now;
      peripheral.Answer();
      central.Answer();
      tpp_link_conn_step(&rig.conn, now, nullptr);
      mirror.Step(now);
      tpp_link_conn_wait(&rig.conn, now + 1);
    }
    return done();
  }
  /// Runs until nothing has been sent for 30 ms and the pump keeps no unit, so that what
  /// a test counts next is its own.
  void Settle() {
    int seen = -1;
    std::uint64_t since = tpp_os_now_ms();
    Run([&] {
      if (fake.notifies != seen || tpp_host_pump_held(&rig.conn.pump) != 0) {
        seen = fake.notifies;
        since = tpp_os_now_ms();
      }
      return tpp_os_now_ms() >= since + 30;
    });
  }
  /// The central connects, asks for the MTU, subscribes; true when both links are OPEN.
  bool Arrive(int att = 247) {
    fake.Connect();
    if (att != 0) {
      fake.Mtu(att);
    }
    fake.Subscribe(true);
    return Run([&] { return peripheral.Open() && central.Open(); });
  }
  /// The states of both links and what each counted, for a failure message.
  std::string Report() {
    std::string s;
    for (tpp_link* l : {peripheral.link, central.link}) {
      tpp_link_counters c = {};
      c.struct_size = sizeof c;
      c.abi_version = TPP_LINK_ABI_VERSION;
      tpp_link_get_counters(l, &c);
      const auto* w = reinterpret_cast<const std::uint32_t*>(&c);
      s += "state=" + std::to_string(tpp_link_get_state(l)) + " [";
      for (unsigned i = 2; i < sizeof c / 4; i++) {
        s += w[i] != 0 ? std::to_string(i) + "=" + std::to_string(w[i]) + " " : "";
      }
      s += "] ";
    }
    return s;
  }
  /// The fake stack.
  Stack& fake;
  /// The peripheral: a conn of the binding.
  Rig rig;
  /// The application of each link.
  App peripheral, central;
  /// The central.
  Mirror mirror;
};

}  // namespace bttest

#endif  // TPP_LINK_BLUETOOTH_TEST_DUO_H_
