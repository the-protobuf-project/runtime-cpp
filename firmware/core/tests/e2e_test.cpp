// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/e2e_test.cpp e2e_test.cpp: the whole way over Link's memory
 * transport: the host switches the lamp, the LED and the relay follow, and a method the
 * application does not have is refused. @ingroup fw_core */
#include "rig.hpp"

using tpp::fw::Life;
using tpp::link::Rpc;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;
namespace fv = fwtest::v1;

namespace {

TEST(EndToEnd, HostSwitchesTheLampAndReadsItBack) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  EXPECT_EQ(r.runner.life(), Life::LinkWait);
  ASSERT_TRUE(r.RunOpen());
  EXPECT_EQ(r.runner.life(), Life::Running);
  ASSERT_TRUE(r.host.switch_lamp(true, r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(r.host.answer.status, Rpc::Ok);
  EXPECT_TRUE(r.host.answer.on);
  EXPECT_EQ(sim::level(fv::kLedPin), 1);
  EXPECT_EQ(sim::level(fv::kRelayPin), 1);
  ASSERT_TRUE(r.host.get(r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_TRUE(r.host.answer.on);
  ASSERT_TRUE(r.host.switch_lamp(false, r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_FALSE(r.host.answer.on);
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
}

TEST(EndToEnd, AMethodTheApplicationDoesNotHaveIsUnimplementedAndTouchesNothing) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  const std::size_t actions = sim::action_count();
  ASSERT_TRUE(r.host.dim(50, r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(r.host.answer.status, Rpc::Unimplemented);
  EXPECT_EQ(sim::action_count(), actions);
}

TEST(EndToEnd, AnIdThatIsNotInTheTableIsRefusedBeforeAnythingIsSent) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  tpp_link_counters before{};
  before.struct_size = sizeof before;
  (void)r.host.conn()->counters(before);
  EXPECT_EQ(r.host.call_unknown_id(r.now), tpp::link::Status::UnknownId);
  r.RunFor(100);
  tpp_link_counters after{};
  after.struct_size = sizeof after;
  (void)r.host.conn()->counters(after);
  EXPECT_EQ(after.packets_out, before.packets_out);  // nothing left the host
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
}

TEST(EndToEnd, APayloadThatIsTooLongIsRefusedAndNeverReachesTheApplication) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  ASSERT_TRUE(r.host.echo(24, r.now).ok());  // 26 bytes encoded: the largest message of
                                             // the table; the application answers it
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(r.host.answer.status, Rpc::Ok);
  EXPECT_EQ(r.host.answer.echoed, 24);
  EXPECT_EQ(r.app.echo_runs, 1);
  // The host's link allows 64 bytes, the device told it 26: one byte more is refused by
  // Link before it leaves.
  EXPECT_EQ(r.host.echo(25, r.now), tpp::link::Status::TooLarge);
  EXPECT_EQ(r.host.echo(60, r.now), tpp::link::Status::TooLarge);
  r.RunFor(200);
  EXPECT_EQ(r.app.echo_runs, 1);
  EXPECT_EQ(r.runner.life(), Life::Running);  // and the device goes on
  ASSERT_TRUE(r.host.get(r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(r.host.answer.status, Rpc::Ok);
}

TEST(EndToEnd, BytesThatAreNotTheRequestAreRefusedAndTheMethodDoesNotRun) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  const std::size_t actions = sim::action_count();
  ASSERT_TRUE(r.host.call_malformed(r.now).ok());
  ASSERT_TRUE(r.RunAnswer());
  EXPECT_EQ(r.host.answer.status, Rpc::InvalidArgument);
  EXPECT_EQ(sim::action_count(), actions);  // Switch did not run: no pin was written
  EXPECT_EQ(sim::level(fv::kLedPin), 0);
}

}  // namespace
