// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/service/service_test.cc The two programs of generator.md 12.11 (C++)
 * over a wire in memory: a device with two services (Thermometer, Device) and a host that
 * uses them, every member of both services in both directions (the programs run once with
 * the device on end 0 and once on end 1), the reply stream with a slow consumer,
 * Step::Ended after a cancel. @ingroup link_tests */
#include "rig.hpp"
#include "link/tests/support/features.h"
#include "gtest/gtest.h"

namespace tpp_test::svc {
namespace {

/// The whole of 12.11: all three calls end, readings arrive, and everything is what the
/// device holds.
void CheckPrograms(int device_end) {
  Rig r;
  ASSERT_TRUE(r.Start(device_end));
  r.device.Preload(8);  // more readings than the window of 2 items
  EXPECT_TRUE(r.RunUntil([&r] { return r.host.Done() && r.host.readings.size() >= 3; }));
  EXPECT_TRUE(r.host.calls[0].ok() && r.host.calls[2].ok());
  EXPECT_TRUE(r.host.calls[1] ==
              (kStreamingBuilt
                   ? Status(Status::Ok)
                   : Status(Status::Unsupported)));  // streaming built out: the stream
                                                     // port answers Unsupported
  EXPECT_EQ(r.host.opened, 4);                       // the four names agreed
  EXPECT_TRUE(r.host.configured);
  EXPECT_EQ(r.device.interval_ms(), 1000U);  // the host set it
  EXPECT_GE(r.host.uptime_ms, 1000U);        // the uptime is the device's clock
  EXPECT_GE(r.host.readings.size(), 3U);
  EXPECT_EQ(r.host.readings[0], 2150);
  if (kStreamingBuilt) {
    EXPECT_TRUE(r.host.replay_status == Rpc::Ok);
    EXPECT_EQ(r.host.old_readings.size(), 5U);
    EXPECT_EQ(r.device.replay_size, 5U);
    EXPECT_FALSE(r.device.replaying());
  }
}

TEST(ServicePrograms, TheDeviceOnEndZeroAndTheHostOnEndOne) {
  CheckPrograms(0);
}
TEST(ServicePrograms, TheDeviceOnEndOneAndTheHostOnEndZero) {
  CheckPrograms(1);
}

TEST(ServicePrograms, TheReplayWaitsForASlowConsumerAndCompletesWhenItConsumes) {
  TPP_SKIP_WITHOUT_STREAMING();
  Rig r;
  ASSERT_TRUE(r.Start(0));
  r.device.Preload(8);
  r.host.keep_items = true;
  EXPECT_TRUE(r.RunUntil([&r] { return r.host.old_readings.size() >= 2; }));
  r.RunUntil([] { return false; },
             400);  // the host takes nothing: the device must not outrun the window of 2
  EXPECT_EQ(r.host.old_readings.size(), 2U);
  EXPECT_TRUE(r.device.replaying());
  EXPECT_FALSE(r.host.replay_done);
  std::uint32_t consumed = 0;
  EXPECT_TRUE(r.RunUntil([&] {  // a slow consumer: one item every 20 ms
    if (r.now % 20 == 0 && consumed < r.host.held && r.host.Consume(1, r.now).ok()) {
      ++consumed;
    }
    return r.host.replay_done;
  }));
  EXPECT_TRUE(r.host.replay_status == Rpc::Ok);
  EXPECT_EQ(r.host.old_readings.size(), 5U);
  EXPECT_EQ(consumed, 3U);  // the window of 2 held the first two items: three credits
                            // were enough for the other three, and the reply came
  EXPECT_FALSE(r.device.replaying());
  EXPECT_TRUE(r.device.ended.empty());  // it finished the call itself: no Step::Ended
}

TEST(ServicePrograms, ACancelledReplayIsEndedForTheDeviceWhichThenTakesTheNextOne) {
  TPP_SKIP_WITHOUT_STREAMING();
  Rig r;
  ASSERT_TRUE(r.Start(0));
  r.device.Preload(8);
  r.host.keep_items = true;
  EXPECT_TRUE(r.RunUntil([&r] { return r.host.old_readings.size() >= 2; }));
  ASSERT_TRUE(r.device.replaying());
  EXPECT_TRUE(r.host.replay_call()
                  .cancel(r.now)
                  .ok());  // the host's done runs inside, with Cancelled
  EXPECT_TRUE(r.host.replay_status == Rpc::Cancelled);
  EXPECT_TRUE(r.RunUntil([&r] { return !r.device.replaying(); }));
  ASSERT_EQ(r.device.ended.size(), 1U);
  EXPECT_TRUE(r.device.ended[0] == Rpc::Cancelled);  // Step::Ended, once, with the reason
  std::uint32_t got = 0;
  Rpc end = Rpc::Unknown;
  const auto call = r.host.thermometer().ReplayReadings().Call(
      ReplayReadingsRequest{.count = 3},
      [&got](Incoming<ReplayReadingsResponse>&) { ++got; }, [&end](Rpc s) { end = s; },
      r.now);
  ASSERT_TRUE(call);  // the device is not Busy any more
  EXPECT_TRUE(r.RunUntil([&end] { return end != Rpc::Unknown; }));
  EXPECT_TRUE(end == Rpc::Ok);
  EXPECT_EQ(got, 3U);
  EXPECT_EQ(r.device.ended.size(), 1U);
}

}  // namespace
}  // namespace tpp_test::svc
