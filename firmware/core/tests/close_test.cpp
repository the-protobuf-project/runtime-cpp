// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/close_test.cpp close_test.cpp: a link that the program
 * itself closes. Link raises no event then, so the runner says it: LinkLost, the outputs
 * that need the link go safe, and it counts once. @ingroup fw_core */
#include "rig.hpp"

using tpp::fw::Life;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {
/// Counts the sessions it hears of.
struct Ear final : tpp::fw::RunnerListener {
  int opens = 0, losses = 0;  ///< How many opened and were lost.
  void record(const tpp::fw::Record&) override {}
  void link_event(const tpp::link::Event& e) override {
    opens += e.code == tpp::link::Ev::Open ? 1 : 0;
    losses += e.code == tpp::link::Ev::Lost ? 1 : 0;
  }
  void round(std::uint64_t) override {}
  std::uint64_t next() const override {
    return UINT64_MAX;
  }
  void stopping() override {}
};
/// Safe after 2 s.
tpp::fw::RunnerOptions Short() {
  tpp::fw::RunnerOptions o;
  o.safe_after_ms = 2000;
  return o;
}
/// Starts r with ear, opens the session and switches the led and the relay on.
bool LampOn(Rig<>& r, Ear& ear) {
  r.runner.listen(ear);
  return r.Start() && r.RunOpen() && r.host.switch_lamp(true, r.now).ok() &&
         r.RunAnswer() && sim::level(fv::kRelayPin) == 1;
}

TEST(Close, ByTheProgramIsALostLinkThatIsToldOnceAndTheOutputGoesSafe) {
  sim::reset();
  Rig<> r(Short());
  Ear ear;
  ASSERT_TRUE(LampOn(r, ear));
  r.device.close();
  r.RunFor(10);
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
  EXPECT_FALSE(r.runner.serving());
  r.RunFor(1900);
  EXPECT_EQ(sim::level(fv::kRelayPin), 1);  // not before safe_after
  r.RunFor(100);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  EXPECT_EQ(sim::level(fv::kLedPin), 1);  // it does not need the link
  r.RunFor(20000);
  EXPECT_EQ(r.app.lost_runs, 1);
  EXPECT_EQ(ear.losses, 1);
}

TEST(Close, InsideARoundTheRunnerComesBackAtOnce) {
  sim::reset();
  Rig<> r(Short());
  Ear ear;
  ASSERT_TRUE(LampOn(r, ear));
  ASSERT_TRUE(r.runner.once(r.now + 1, [&r](std::uint64_t) { r.device.close(); }).ok());
  EXPECT_LE(r.runner.run_due(r.now + 1),
            r.now + 1);  // not "sleep for ever": the loss is told in the next round
  const std::uint64_t next = r.runner.run_due(r.now + 1);
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
  EXPECT_LE(next, r.now + 1 + 2000);
}

TEST(Close, AHostThatClosedFirstIsNotCountedAgain) {
  sim::reset();
  Rig<> r(Short());
  Ear ear;
  ASSERT_TRUE(LampOn(r, ear));
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([&] { return ear.losses == 1; }, 60000));
  r.device.close();
  r.RunFor(5000);
  EXPECT_EQ(ear.losses, 1);
  EXPECT_EQ(r.app.lost_runs, 1);
}

TEST(Close, AnotherConnectionIsANewSession) {
  sim::reset();
  tpp::link::memory::Wire<244> second;
  Rig<> r(Short());
  Ear ear;
  ASSERT_TRUE(LampOn(r, ear));
  r.host.Close();
  r.device.close();
  auto made = tpp::link::memory::Connect(
      r.store, second.a(),
      fv::LinkConfig());  // the same memory, before the runner had a round
  ASSERT_TRUE(made.ok());
  r.device = made.value();
  ASSERT_TRUE(r.runner.attach(r.device).ok());
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
  ASSERT_TRUE(r.host.Start(second.b()));
  ASSERT_TRUE(r.RunUntil([&] { return r.runner.life() == Life::Running; }, 60000));
  EXPECT_EQ(ear.losses, 1);
  EXPECT_EQ(ear.opens, 2);
  EXPECT_EQ(r.app.up_runs, 2);
  r.host.Close();
  r.device.close();
}

TEST(Close, AnOutputSwitchedOnWhileThereIsNoLinkGoesSafeToo) {
  sim::reset();
  Rig<> r(Short());
  Ear ear;
  ASSERT_TRUE(LampOn(r, ear));
  r.device.close();
  r.RunFor(3000);
  ASSERT_EQ(sim::level(fv::kRelayPin), 0);
  ASSERT_EQ(r.runner.life(), Life::LinkLost);
  for (int again = 0; again < 2;
       ++again) {  // the application does it by itself, for example from an alarm
    r.app.parts.relay.set(true);
    r.RunFor(1900);
    EXPECT_EQ(sim::level(fv::kRelayPin), 1);
    r.RunFor(200);
    EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  }
}

}  // namespace
