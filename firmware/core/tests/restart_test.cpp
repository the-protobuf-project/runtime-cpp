// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/restart_test.cpp restart_test.cpp: a restart in EACH life
 * state (power loss, and a crash) comes back through Boot with every output at its safe
 * level before anything else runs. @ingroup fw_core */
#include <memory>

#include "rig.hpp"

using tpp::fw::Life;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {
/// How a restart happens.
enum class How : std::uint8_t {
  PowerLoss,
  Crash
};
/// What the first actions of a start must be: the safe setups of both outputs, then
/// nothing of the application before them.
void ExpectSafeFirst() {
  ASSERT_GE(sim::action_count(), 2u);
  EXPECT_EQ(sim::action_at(0).kind, sim::Kind::Setup);
  EXPECT_EQ(sim::action_at(0).pin, fv::kLedPin);
  EXPECT_EQ(sim::action_at(0).level, 0);
  EXPECT_EQ(sim::action_at(1).kind, sim::Kind::Setup);
  EXPECT_EQ(sim::action_at(1).pin, fv::kRelayPin);
  EXPECT_EQ(sim::action_at(1).level, 0);
}
/// Brings a rig to the state, with the led and the relay on where the state lets them be
/// on. False when it could not.
bool Reach(Rig<>& r, Life state) {
  switch (state) {
    case Life::Boot:
      return r.runner.life() == Life::Boot;  // nothing has run
    case Life::Check:
      return r.runner.boot(r.now).ok() && r.runner.life() == Life::Check;
    case Life::LinkWait:
      if (!r.Start(false)) {
        return false;
      }
      return r.app.parts.led.set(true) == 0 && r.app.parts.relay.set(true) == 0 &&
             r.runner.life() == Life::LinkWait;
    case Life::Running:
      if (!r.Start() || !r.RunOpen()) {
        return false;
      }
      return r.host.switch_lamp(true, r.now).ok() && r.RunAnswer() &&
             sim::level(fv::kRelayPin) == 1;
    case Life::LinkLost:
      if (!r.Start() || !r.RunOpen() || !r.host.switch_lamp(true, r.now).ok() ||
          !r.RunAnswer()) {
        return false;
      }
      r.host.Close();
      return r.RunUntil([&r] { return r.runner.life() == Life::LinkLost; }, 60000);
    default:
      return false;
  }
}
/// Restarts the chip as How says.
void Restart(How how) {
  if (how == How::PowerLoss) {
    sim::power_loss();
  } else {
    sim::crash();
    sim::warm_restart();
  }
}

TEST(RestartInEachLife, FromEveryStateAfterAPowerLossTheDeviceStartsAgainSafeFirst) {
  for (const Life state :
       {Life::Boot, Life::Check, Life::LinkWait, Life::Running, Life::LinkLost}) {
    sim::reset();
    {
      Rig<> before;
      ASSERT_TRUE(Reach(before, state)) << tpp::fw::LifeName(state);
      EXPECT_EQ(before.runner.life(), state);
    }
    Restart(How::PowerLoss);
    EXPECT_EQ(sim::action_count(), 0u);
    Rig<> after;
    ASSERT_TRUE(after.Start()) << tpp::fw::LifeName(state);
    ExpectSafeFirst();
    EXPECT_EQ(after.runner.boot_info().reason, TPP_HW_RESET_POWER_ON);
    EXPECT_EQ(after.runner.life(), Life::LinkWait) << tpp::fw::LifeName(state);
    EXPECT_EQ(sim::level(fv::kLedPin), 0) << tpp::fw::LifeName(state);
    EXPECT_EQ(sim::level(fv::kRelayPin), 0) << tpp::fw::LifeName(state);
    ASSERT_TRUE(after.RunOpen());  // and the device is useful again
  }
}

TEST(RestartInEachLife,
     FromEveryStateAfterACrashTheDeviceStartsAgainSafeFirstAndCountsIt) {
  for (const Life state :
       {Life::Boot, Life::Check, Life::LinkWait, Life::Running, Life::LinkLost}) {
    sim::reset();
    {
      Rig<> before;
      ASSERT_TRUE(Reach(before, state)) << tpp::fw::LifeName(state);
    }
    Restart(How::Crash);
    Rig<> after;
    ASSERT_TRUE(after.Start()) << tpp::fw::LifeName(state);
    ExpectSafeFirst();
    EXPECT_EQ(after.runner.boot_info().reason, TPP_HW_RESET_CRASH);
    EXPECT_EQ(after.runner.life(), Life::LinkWait) << tpp::fw::LifeName(state);
    EXPECT_EQ(sim::level(fv::kRelayPin), 0) << tpp::fw::LifeName(state);
  }
}

TEST(RestartInEachLife, FromSafeAPowerLossIsACleanStartAndNotSafeAgain) {
  sim::reset();
  {
    Rig<> first;
    ASSERT_TRUE(first.Start(false));
  }
  for (int i = 0; i < 3; ++i) {
    sim::crash();
    sim::warm_restart();
    Rig<> r;
    ASSERT_TRUE(r.Start(false));
    if (i == 2) {
      EXPECT_EQ(r.runner.life(), Life::Safe);
    }
  }
  sim::power_loss();
  Rig<> after;
  ASSERT_TRUE(after.Start());
  ExpectSafeFirst();
  EXPECT_EQ(after.runner.life(),
            Life::LinkWait);  // the power came back: the count is gone, the device is not
                              // stuck in Safe for ever
  EXPECT_TRUE(after.runner.boot_info().fresh);
}

TEST(RestartInEachLife, FromSafeACrashIsSafeAgain) {
  sim::reset();
  {
    Rig<> first;
    ASSERT_TRUE(first.Start(false));
  }
  for (int i = 0; i < 4; ++i) {
    sim::crash();
    sim::warm_restart();
    Rig<> r;
    ASSERT_TRUE(r.Start(false));
    ExpectSafeFirst();
    if (i >= 2) {
      EXPECT_EQ(r.runner.life(), Life::Safe) << i;
    }
  }
}

TEST(RestartInEachLife,
     ARestartThatTheApplicationAsksForPutsEveryOutputSafeAndStopsTheRound) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(Reach(r, Life::Running));
  ASSERT_TRUE(r.runner.restart(r.now).ok());
  EXPECT_EQ(sim::restart_requests(), 1u);
  EXPECT_EQ(sim::level(fv::kLedPin), 0);  // the led was on: now at its safe level
  EXPECT_EQ(sim::level(fv::kRelayPin), 0);
  EXPECT_EQ(r.runner.life(), Life::Boot);
  EXPECT_EQ(r.runner.run_due(r.now + 1), UINT64_MAX);  // nothing runs any more
}

}  // namespace
