// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/early_session_test.cpp early_session_test.cpp: the session
 * opens before Runner::start(): the device must still go LinkWait and Running, and the
 * application hears of it once. @ingroup fw_core */
#include "claim_rig.hpp"

using tpp::fw::Life;
using tpp::link::Rpc;
using tpp_fw_test::ClaimRig;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {
/// Does all of an entry but start(), pumps both ends until the session is open, and only
/// then starts.
bool StartLate(ClaimRig& r, bool claim) {
  if (!r.wire.status() || !r.app.wire(r.runner)) {
    return false;
  }
  if (claim) {
    r.runner.claim_by(r.claim);
  }
  if (!r.runner.boot(r.now)) {
    return false;
  }
  auto made = tpp::link::memory::Connect(r.memory, r.wire.a(), fv::LinkConfig());
  if (!made) {
    return false;
  }
  r.device = made.value();
  if (!r.app.bind(r.device, r.runner)) {
    return false;
  }
  if (claim && !tpp::fw::ServeClaim(r.device, r.claim, r.runner)) {
    return false;
  }
  if (!r.host.Start(r.wire.b())) {
    return false;
  }
  for (int i = 0; i < 5000; ++i, ++r.now) {
    r.device.pump(r.now);
    r.host.pump(r.now);
  }
  return r.host.opened && r.runner.life() == Life::Check && r.runner.start(r.now).ok();
}
/// Checks that the device runs, by the way LinkWait, and that the application heard of
/// the session once.
void ExpectRuns(ClaimRig& r) {
  EXPECT_EQ(r.runner.life(), Life::Running);
  EXPECT_EQ(r.app.started_runs, 1);
  EXPECT_EQ(r.app.up_runs, 1);
  const std::uint32_t moves = r.runner.machine().moves();
  EXPECT_EQ(r.runner.machine().move_at(moves - 2).to, Life::LinkWait);
  EXPECT_EQ(r.Switch(true), Rpc::Ok);
}

TEST(EarlySession, WithTheClaimOff) {
  sim::reset();
  ClaimRig r;
  ASSERT_TRUE(StartLate(r, false));
  r.For(50);
  ExpectRuns(r);
}

TEST(EarlySession, WithTheClaimOnAndAnOwner) {
  sim::reset();
  {
    auto first = tpp_fw_test::Up();
    ASSERT_EQ(first->Claim(), 0);
  }
  sim::warm_restart();
  ClaimRig r;
  ASSERT_TRUE(StartLate(r, true));
  r.For(50);
  ExpectRuns(r);
}

TEST(EarlySession, WithTheClaimOnAndNoOwner) {
  sim::reset();
  ClaimRig r;
  ASSERT_TRUE(StartLate(r, true));
  r.For(50);
  EXPECT_EQ(r.runner.life(), Life::Unclaimed);
  EXPECT_EQ(r.app.up_runs, 0);
  EXPECT_EQ(r.Claim(), 0);
  r.For(5);
  ExpectRuns(r);
}

TEST(EarlySession, OneThatIsClosedAgainBeforeTheStartIsNone) {
  sim::reset();
  ClaimRig r;
  ASSERT_TRUE(r.app.wire(r.runner).ok() && r.runner.boot(r.now).ok());
  r.device = tpp::link::memory::Connect(r.memory, r.wire.a(), fv::LinkConfig()).value();
  ASSERT_TRUE(r.app.bind(r.device, r.runner).ok() && r.host.Start(r.wire.b()));
  for (int i = 0; i < 5000 && !r.host.opened; ++i, ++r.now) {
    r.device.pump(r.now);
    r.host.pump(r.now);
  }
  ASSERT_TRUE(r.host.opened);
  r.device.close();
  ASSERT_TRUE(r.runner.start(r.now).ok());
  r.For(10);
  EXPECT_EQ(r.runner.life(), Life::LinkWait);
  EXPECT_EQ(r.app.up_runs, 0);
  EXPECT_EQ(r.app.lost_runs, 0);
}

}  // namespace
