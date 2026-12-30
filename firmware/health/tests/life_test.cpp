// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/tests/life_test.cpp life_test.cpp: the life machine alone (every
 * move allowed or refused) and each move of a device over a real session in memory.
 * @ingroup fw_health */
#include "rig.hpp"

using tpp::fw::CanMove;
using tpp::fw::Life;
using tpp::fw::LifeMachine;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;

namespace {
constexpr Life kAll[] = {Life::Boot,    Life::Check,    Life::Unclaimed, Life::LinkWait,
                         Life::Running, Life::LinkLost, Life::Safe};
/// True for the moves of the design.
bool Designed(Life from, Life to) {
  if (from == to) {
    return false;
  }
  if (to == Life::Boot) {
    return true;  // a restart, from anywhere
  }
  switch (from) {
    case Life::Boot:
      return to == Life::Check || to == Life::Safe;
    case Life::Check:
      return to == Life::Unclaimed || to == Life::LinkWait || to == Life::Safe;
    case Life::Unclaimed:
      return to == Life::LinkWait;
    case Life::LinkWait:
      return to == Life::Running;
    case Life::Running:
      return to == Life::LinkLost;
    case Life::LinkLost:
      return to == Life::Running;
    default:
      return false;  // Safe leaves only by a restart
  }
}

TEST(Life, EveryPairOfStatesIsAllowedOrRefusedAsTheDesignSays) {
  for (const Life from : kAll) {
    for (const Life to : kAll) {
      EXPECT_EQ(CanMove(from, to), Designed(from, to))
          << tpp::fw::LifeName(from) << " to " << tpp::fw::LifeName(to);
    }
  }
}

TEST(Life, TheNumbersAreTheHealthByteAndTheNamesAreRead) {
  EXPECT_EQ(static_cast<int>(Life::Boot), 0);
  EXPECT_EQ(static_cast<int>(Life::Check), 1);
  EXPECT_EQ(static_cast<int>(Life::Unclaimed), 2);
  EXPECT_EQ(static_cast<int>(Life::LinkWait), 3);
  EXPECT_EQ(static_cast<int>(Life::Running), 4);
  EXPECT_EQ(static_cast<int>(Life::LinkLost), 5);
  EXPECT_EQ(static_cast<int>(Life::Safe), 7);
  EXPECT_STREQ(tpp::fw::LifeName(Life::LinkWait), "LinkWait");
  EXPECT_STREQ(tpp::fw::LifeName(Life::Safe), "Safe");
  EXPECT_STREQ(tpp::fw::LifeName(Life::Unclaimed), "Unclaimed");
  // A number past the last state, as a newer version could send.
  // NOLINTBEGIN(clang-analyzer-optin.core.EnumCastOutOfRange)
  const auto unknown = static_cast<Life>(6);
  // NOLINTEND(clang-analyzer-optin.core.EnumCastOutOfRange)
  EXPECT_STREQ(tpp::fw::LifeName(unknown), "?");
  EXPECT_FALSE(CanMove(unknown, Life::Boot) && CanMove(unknown, Life::Check));
}

TEST(Life, TheMachineRefusesABadMoveAndKeepsItsState) {
  LifeMachine m;
  EXPECT_EQ(m.state(), Life::Boot);
  EXPECT_EQ(m.move(Life::Running), tpp::link::Status::BadState);
  EXPECT_EQ(m.move(Life::Boot), tpp::link::Status::BadState);
  EXPECT_EQ(m.state(), Life::Boot);
  EXPECT_EQ(m.moves(), 0u);
  EXPECT_TRUE(m.move(Life::Check).ok());
  EXPECT_EQ(m.moves(), 1u);
  EXPECT_EQ(m.move_at(0).from, Life::Boot);
  EXPECT_EQ(m.move_at(0).to, Life::Check);
  EXPECT_EQ(m.move_at(5).to, Life::Boot);  // no such move: a zero one
}

TEST(Life, TheHistoryKeepsTheLastMovesOnly) {
  LifeMachine m;
  for (int i = 0; i < 40; ++i) {
    ASSERT_TRUE(m.move(Life::Check).ok());
    ASSERT_TRUE(m.move(Life::Boot).ok());
  }
  EXPECT_EQ(m.moves(), 80u);
  EXPECT_EQ(m.move_at(79).to, Life::Boot);
  EXPECT_EQ(m.move_at(78).to, Life::Check);
  EXPECT_EQ(m.move_at(10).to, Life::Boot);  // too old: gone
}

TEST(Life, ADeviceWalksBootCheckLinkWaitRunningLinkLostRunning) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  EXPECT_EQ(r.runner.life(), Life::LinkWait);  // Boot and Check were left by start
  EXPECT_EQ(r.app.started_runs, 1);
  EXPECT_EQ(r.app.up_runs, 0);
  EXPECT_FALSE(r.runner.serving());
  ASSERT_TRUE(r.RunOpen());
  EXPECT_TRUE(r.runner.serving());
  EXPECT_EQ(r.app.up_runs, 1);
  r.host.Close();  // the host goes away: the device's link ends
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::LinkLost; }, 60000));
  EXPECT_FALSE(r.runner.serving());
  EXPECT_EQ(r.app.lost_runs, 1);
  const auto& m = r.runner.machine();
  ASSERT_EQ(m.moves(), 4u);
  const Life want[] = {Life::Check, Life::LinkWait, Life::Running, Life::LinkLost};
  for (std::uint32_t i = 0; i < 4; ++i) {
    EXPECT_EQ(m.move_at(i).to, want[i]) << i;
    EXPECT_EQ(m.move_at(i).from, i == 0 ? Life::Boot : want[i - 1]) << i;
  }
}

TEST(Life, ALostSessionThatComesBackIsRunningAgain) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  r.host.Close();
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::LinkLost; }, 60000));
  EXPECT_EQ(r.app.lost_runs, 1);
  ASSERT_TRUE(r.host.Reopen());  // the host comes back over the same wire
  ASSERT_TRUE(r.RunUntil([&r] { return r.runner.life() == Life::Running; }, 60000));
  EXPECT_EQ(r.app.up_runs, 2);
  EXPECT_EQ(r.runner.machine().move_at(4).from, Life::LinkLost);
  EXPECT_EQ(r.runner.machine().move_at(4).to, Life::Running);
  ASSERT_TRUE(r.host.get(r.now).ok());
  ASSERT_TRUE(r.RunAnswer());  // and it serves again
  EXPECT_EQ(r.host.answer.status, tpp::link::Rpc::Ok);
}

}  // namespace
