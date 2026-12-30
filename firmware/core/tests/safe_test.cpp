// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/safe_test.cpp safe_test.cpp: outputs go to their safe level
 * after the link has been lost for safe_after, not before; an output that does not need
 * the link is left alone; a silent peer is found by the PING that the runner sends while
 * an output is away from safe. @ingroup fw_core */
#include "rig.hpp"

using tpp::fw::Life;
using tpp::fw::RunnerOptions;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {
/// Times that are short enough for a test: safe after 2 s.
RunnerOptions Short() {
  RunnerOptions o;
  o.safe_after_ms = 2000;
  return o;
}
/// Opens the session and switches the lamp on; the led and the relay are on.
bool LampOn(Rig<>& r) {
  return r.RunOpen() && r.host.switch_lamp(true, r.now).ok() && r.RunAnswer() &&
         sim::level(fv::kLedPin) == 1 && sim::level(fv::kRelayPin) == 1;
}

TEST(Safe, AfterSafeAfterOfALostLinkTheOutputThatNeedsTheLinkIsSafeAndTheOtherIsNot) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(LampOn(r));
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::LinkLost; }, 60000));
  const std::uint64_t lost_at = r.now;
  EXPECT_EQ(sim::level(fv::kRelayPin), 1);  // not at once
  r.RunFor(1900);
  EXPECT_EQ(sim::level(fv::kRelayPin), 1);  // not before safe_after
  ASSERT_TRUE(r.RunUntil([] { return sim::level(fv::kRelayPin) == 0; }, 1000));
  EXPECT_GE(r.now - lost_at, 1990u);
  EXPECT_LE(r.now - lost_at, 2100u);
  EXPECT_EQ(sim::level(fv::kLedPin),
            1);  // the LED does not need the link: it keeps what the application set
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
}

TEST(Safe, TheOutputStaysSafeWhenTheLinkComesBackUntilItIsCommandedAgain) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(LampOn(r));
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([] { return sim::level(fv::kRelayPin) == 0; }, 60000));
  ASSERT_TRUE(r.host.Reopen());
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::Running; }, 60000));
  r.RunFor(3000);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  ASSERT_TRUE(r.host.switch_lamp(true, r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(sim::level(fv::kRelayPin), 1);
}

TEST(Safe, ALinkThatComesBackBeforeSafeAfterKeepsTheOutput) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(LampOn(r));
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::LinkLost; }, 60000));
  r.RunFor(500);
  ASSERT_TRUE(r.host.Reopen());
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::Running; }, 60000));
  r.RunFor(5000);
  EXPECT_EQ(sim::level(fv::kRelayPin), 1);
}

TEST(Safe, AnOutputThatWasNeverSwitchedOnIsNotWrittenAgain) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::LinkLost; }, 60000));
  r.RunFor(5000);
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
}

TEST(Safe, ASilentPeerIsFoundByThePingAndTheOutputGoesSafe) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(LampOn(r));
  // The host stops answering and does not close: only the PING of the runner can find
  // out.
  for (std::uint32_t i = 0; i < 120000 && sim::level(fv::kRelayPin) == 1; ++i, ++r.now) {
    r.runner.run_due(r.now);
  }
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
  EXPECT_EQ(sim::level(fv::kLedPin), 1);
}

TEST(Safe, NoPingIsSentWhileNoOutputIsAwayFromSafe) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  r.RunFor(200);
  tpp_link_counters before{};
  before.struct_size = sizeof before;
  (void)r.device->counters(before);
  r.RunFor(20000);
  tpp_link_counters after{};
  after.struct_size = sizeof after;
  (void)r.device->counters(after);
  EXPECT_EQ(after.packets_out,
            before.packets_out);  // an idle device with nothing to guard is silent
  ASSERT_TRUE(r.app.parts.relay.set(true) == 0);
  r.RunFor(20000);
  (void)r.device->counters(after);
  EXPECT_GT(after.packets_out, before.packets_out);  // with the relay on, it keeps asking
  EXPECT_EQ(r.runner.life(), Life::Running);         // and a living peer answers
}

TEST(Safe, AnIdleDeviceWithNothingToGuardAsksForNoTimeAtAll) {
  sim::reset();
  Rig<> r(Short());
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  r.RunFor(300);
  EXPECT_EQ(r.runner.run_due(r.now),
            UINT64_MAX);  // no timer: the runner sleeps until the link or a post wakes it
}

}  // namespace
