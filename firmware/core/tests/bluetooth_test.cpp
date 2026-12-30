// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/core/tests/bluetooth_test.cpp bluetooth_test.cpp: the runner on Link's Bluetooth transport, over the fake stack of Link's own tests (no radio). A phone that goes away is lost at once, not after a
 * PING; the relay, an output that needs the link, goes safe; and the phone, or another one, can come back any number of times with no restart of the device. @ingroup fw_core */
#include <atomic>
#include <thread>

#include "gtest/gtest.h"
#include "link/drivers/bluetooth/bluetooth.hpp"
#include "link/drivers/bluetooth/test/duo.h"
#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

namespace {

namespace sim = tpp::fw::sim;

/// The pin of the relay.
constexpr std::uint32_t kRelay = 3;
/// One output that needs the link.
constexpr tpp::fw::Wire kWiring[] = {{"relay", kRelay, tpp::fw::Role::Output, tpp::fw::Active::High, 0, true}};
/// The sizes of the link, as the generator writes them (the stream of a serial line is on there too).
constexpr tpp::link::Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64, .stream = true};
/// The names that the central of Link's tests has.
const tpp::link::Config kConfig{.names = {.count = 3, .digest = 0x14BBBE7F}, .schema_digest = 0xBCA9AFE5};

/// The device: started like the generated entry, with run() on a task of its own, and a central that a test moves.
struct Device {
  tpp::link::bluetooth::Memory<> memory;                                 ///< The queue of the radio: before the store, which ends first.
  tpp::link::Storage<kLimits> store;                                     ///< The memory of the link.
  tpp::fw::Runner runner{tpp::fw::RunnerOptions{.safe_after_ms = 100}};  ///< The runner; an output that needs the link goes safe after 0.1 s.
  tpp::fw::Led relay{kWiring[0]};                                        ///< The relay.
  btfake::Stack& stack = btfake::Stack::Get();                           ///< The stack.
  bttest::App phone;                                                     ///< The application of the central.
  bttest::Mirror central{phone, stack};                                  ///< The central.
  std::atomic<int> ups{0};                                               ///< How many sessions opened.
  std::atomic<int> losses{0};                                            ///< How many were lost.
  std::thread task;                                                      ///< The task of the runner.

  /// Boots, opens Bluetooth, starts and runs.
  bool Start() {
    stack.Reset();
    sim::reset();
    if (!runner.wire(kWiring) || !runner.add(relay) || !runner.boot(tpp_os_now_ms())) {
      return false;
    }
    auto made = tpp::link::bluetooth::Connect(store, memory, "relay", kConfig);
    if (!made) {
      return false;
    }
    runner.on_link_up(tpp::fw::Hook<std::uint64_t>([this](std::uint64_t) {
      relay.set(true);
      ++ups;
    }));
    runner.on_link_lost(tpp::fw::Hook<std::uint64_t>([this](std::uint64_t) { ++losses; }));
    if (!runner.attach(made.value()) || !runner.start(tpp_os_now_ms())) {
      return false;
    }
    central.Make();
    task = std::thread([this] { runner.run(); });
    return true;
  }
  /// Steps the central until done() or ms of real time have passed; true when done.
  bool Until(const std::function<bool()>& done, std::uint64_t ms = 5000) {
    for (const std::uint64_t end = tpp_os_now_ms() + ms; tpp_os_now_ms() < end && !done();) {
      central.Step(tpp_os_now_ms());
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
  }
  /// A phone connects and subscribes; true when the session is open.
  bool Arrive() {
    const int before = ups;
    stack.Connect();
    stack.Mtu(247);
    stack.Subscribe(true);
    return Until([this, before] { return ups == before + 1; });
  }
  /// Ends the task.
  ~Device() {
    runner.stop();
    if (task.joinable()) {
      task.join();
    }
  }
};

/// Ends the task of the fake stack after each test, when the device of the test is gone.
class Bluetooth : public testing::Test {
 protected:
  void TearDown() override {
    btfake::Stack::Get().Reset();
  }
};

TEST_F(Bluetooth, APhoneThatGoesIsLostAtOnceAndAnotherCanCome) {
  Device d;
  ASSERT_TRUE(d.Start());
  EXPECT_EQ(d.stack.name, "relay");
  EXPECT_EQ(d.stack.encrypted, 0u);  // Link's default: anybody in range
  for (int round = 1; round <= 5; ++round) {
    ASSERT_TRUE(d.Arrive()) << round;
    ASSERT_TRUE(d.Until([] { return sim::level(kRelay) == 1; })) << round;
    d.stack.Drop();
    EXPECT_TRUE(d.Until([&] { return d.losses == round; }, 1000)) << round;  // without check_peer the PING of the relay would come after 2.5 s
    EXPECT_TRUE(d.Until([] { return sim::level(kRelay) == 0; }, 2000)) << round;
  }
  EXPECT_EQ(d.stack.starts, 1);  // the stack ran all the time
  EXPECT_EQ(d.stack.stops, 0);
}

TEST_F(Bluetooth, StopEndsARunnerThatSleepsInTheWaitOfTheTransport) {
  tpp::link::bluetooth::Memory<> memory;
  tpp::link::Storage<kLimits> store;
  btfake::Stack::Get().Reset();
  tpp::fw::Runner runner;
  auto made = tpp::link::bluetooth::Connect(store, memory, "x", kConfig);
  ASSERT_TRUE(made && runner.attach(made.value()));
  std::atomic<bool> ended{false};
  std::thread task([&] {
    runner.run();
    ended = true;
  });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));  // nothing is due and no phone is there: it sleeps with no end
  runner.stop();
  for (int i = 0; i < 2000 && !ended; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  EXPECT_TRUE(ended);
  if (!ended) {
    (void)made.value().wake();  // so that a failure is a failure and not a hang
  }
  task.join();
}

TEST_F(Bluetooth, AConnectionWithoutASubscriptionIsNoSession) {
  Device d;
  ASSERT_TRUE(d.Start());
  d.stack.Connect();
  EXPECT_FALSE(d.Until([&] { return d.ups != 0; }, 100));
  d.stack.Drop();
  ASSERT_TRUE(d.Arrive());
  EXPECT_EQ(d.losses, 0);
}

}  // namespace
