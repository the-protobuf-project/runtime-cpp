// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/tests/dimmer_test.cpp dimmer_test.cpp: the Dimmer over the
 * simulated chip: safe at Boot, the value, the active level, and the safe value after a
 * lost link (with the runner and a host). @ingroup fw_parts */
#include "more_app.hpp"
#include "rig.hpp"
#include "tpp/hw_sim_analog.hpp"

using tpp::fw::Active;
using tpp::fw::Dimmer;
using tpp::fw::Role;
using tpp::fw::Runner;
using tpp::fw::RunnerOptions;
using tpp::fw::Wire;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;

namespace {
constexpr Wire kDim{"dimmer", 10, Role::Output, Active::High, 0, false};
constexpr Wire kInverted{"fan",       12, Role::Output,
                         Active::Low, 1,  false};  // active low, safe level high = off
constexpr Wire kOnSafe{"light",      13, Role::Output,
                       Active::High, 1,  false};  // safe is full on

TEST(Dimmer, BootMakesThePinSafeAndThenPwmAtTheSafeValueAndStartKeepsIt) {
  sim::reset();
  Dimmer dim(kDim, 5000);
  Runner runner;
  const Wire table[] = {kDim};
  ASSERT_TRUE(runner.wire(table).ok());
  ASSERT_TRUE(runner.add(dim).ok());
  ASSERT_TRUE(runner.boot(1000).ok());
  ASSERT_EQ(sim::action_count(),
            2u);  // the pin is a low output first, then it is a PWM output at the safe
                  // value: nothing else is shown in between
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
  EXPECT_EQ(sim::action_at(0).level, 0);
  EXPECT_EQ(sim::action_at(1).kind, sim::Kind::Pwm);
  EXPECT_EQ(sim::action_at(1).level, 0);
  EXPECT_EQ(sim::action_at(1).mode, 5000);
  ASSERT_TRUE(runner.start(1000).ok());
  ASSERT_EQ(sim::action_count(),
            3u);  // start writes the safe value again, which changes nothing
  EXPECT_EQ(sim::action_at(2).level, 0);
  EXPECT_EQ(sim::action_at(2).mode, 0);
  EXPECT_TRUE(sim::pwm_active(10));
  EXPECT_EQ(sim::pwm_hz(10), 5000u);
  EXPECT_EQ(sim::pwm_permille(10), 0u);
}

TEST(Dimmer, SetGivesTheValueAndRefusesMoreThanFull) {
  sim::reset();
  Dimmer dim(kDim);
  ASSERT_EQ(dim.start(), 0);
  EXPECT_EQ(dim.set(500), 0);
  EXPECT_EQ(sim::pwm_permille(10), 500u);
  EXPECT_EQ(dim.value(), 500u);
  EXPECT_EQ(dim.set(1000), 0);
  EXPECT_EQ(sim::pwm_permille(10), 1000u);  // a steady high
  EXPECT_EQ(dim.set(1001), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(dim.status(), 0);     // the caller's fault: the part is not faulty
  EXPECT_EQ(dim.value(), 1000u);  // as it was
  EXPECT_EQ(sim::pwm_permille(10), 1000u);
  EXPECT_EQ(dim.set(0), 0);
  EXPECT_EQ(sim::pwm_permille(10), 0u);
}

TEST(Dimmer, AnActiveLowPartHasItsPinHighForTheRestOfThePeriod) {
  sim::reset();
  Dimmer fan(kInverted);
  ASSERT_EQ(fan.start(), 0);
  EXPECT_EQ(fan.value(), 0u);  // safe level 1 on an active low part is off
  EXPECT_EQ(sim::pwm_permille(12), 1000u);
  ASSERT_EQ(fan.set(250), 0);
  EXPECT_EQ(sim::pwm_permille(12), 750u);
  EXPECT_EQ(fan.value(), 250u);
}

TEST(Dimmer, TheSafeValueCanBeFullOn) {
  sim::reset();
  Dimmer light(kOnSafe);
  EXPECT_EQ(light.safe_value(), 1000u);
  ASSERT_EQ(light.start(), 0);
  EXPECT_EQ(sim::pwm_permille(13), 1000u);
  ASSERT_EQ(light.set(100), 0);
  EXPECT_EQ(light.make_safe(), 0);
  EXPECT_EQ(sim::pwm_permille(13), 1000u);
}

TEST(Dimmer, MakeSafeWorksBeforeStartAndOnlyAPartThatNeedsTheLinkIsAwayFromSafe) {
  sim::reset();
  constexpr Wire needs{"motor", 14, Role::Output, Active::High, 0, true};
  Dimmer motor(needs, 20000);
  Dimmer free_one(kDim);
  EXPECT_EQ(motor.make_safe(), 0);  // the pin becomes a PWM output at the safe value
  EXPECT_TRUE(sim::pwm_active(14));
  ASSERT_EQ(motor.set(700), 0);
  ASSERT_EQ(free_one.set(700), 0);  // a set before start sets the pin up at this value
  EXPECT_TRUE(motor.needs_link());
  EXPECT_TRUE(motor.away_from_safe());
  EXPECT_FALSE(free_one.away_from_safe());
  EXPECT_EQ(motor.make_safe(), 0);
  EXPECT_FALSE(motor.away_from_safe());
  EXPECT_EQ(sim::pwm_permille(14), 0u);
}

TEST(Dimmer, TheChipRefusesAndThePartKeepsItsValue) {
  sim::reset();
  constexpr Wire bad{"ghost", 64, Role::Output, Active::High, 0, false};
  Dimmer ghost(bad);
  EXPECT_LT(ghost.start(), 0);
  EXPECT_LT(ghost.status(), 0);
  EXPECT_LT(ghost.set(500), 0);
  EXPECT_EQ(ghost.value(), 0u);
  Dimmer d(kDim, 0);  // a frequency of 0 is no frequency
  EXPECT_EQ(d.start(), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_FALSE(sim::pwm_active(10));
  for (std::uint32_t pin = 1; pin <= sim::kPwmChannels;
       ++pin) {  // all the channels of the chip
    ASSERT_EQ(tpp_hw_pwm_setup(pin, 1000, 0), 0);
  }
  Dimmer late(kDim);
  EXPECT_EQ(late.start(), TPP_LINK_E_BUSY);
  EXPECT_EQ(tpp_hw_pwm_write(30, 10), TPP_LINK_E_BAD_STATE);
}

TEST(Dimmer, AfterALostLinkADimmerThatNeedsTheLinkGoesToItsSafeValue) {
  sim::reset();
  RunnerOptions o;
  o.safe_after_ms = 2000;
  Rig<tpp_fw_test::MoreDevice> r(o);
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  ASSERT_TRUE(r.host.dim(60, r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(sim::pwm_permille(tpp_fw_test::kDimPin), 600u);
  EXPECT_EQ(sim::pwm_hz(tpp_fw_test::kDimPin), 20000u);
  r.host.Close();
  ASSERT_TRUE(
      r.RunUntil([&r] { return r.runner.life() == tpp::fw::Life::LinkLost; }, 60000));
  r.RunFor(1900);
  EXPECT_EQ(sim::pwm_permille(tpp_fw_test::kDimPin), 600u);  // not before safe_after
  ASSERT_TRUE(
      r.RunUntil([] { return sim::pwm_permille(tpp_fw_test::kDimPin) == 0; }, 1000));
  EXPECT_EQ(r.app.parts.dimmer.value(), 0u);
}

}  // namespace
