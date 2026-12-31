// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/feature_check_test.cpp feature_check_test.cpp: FeatureCheck
 * (docs/grants.md) on its own, and in a Server that reads the granted bits of a grant at
 * each call. @ingroup fw_app */
#include <gtest/gtest.h>

#include <cstdint>

#include "tpp/firmware.hpp"
#include "tpp/hw_sim.hpp"

using tpp::link::Rpc;
namespace sim = tpp::fw::sim;

namespace {

TEST(FeatureCheck, LetsAMethodRunOnlyWithEveryBitGranted) {
  sim::reset();
  tpp::fw::Runner runner;
  const tpp::fw::MethodDesc free{.id = 1, .name = "x.Free", .features = 0};
  const tpp::fw::MethodDesc fade{.id = 2, .name = "x.Fade", .features = 0b110};
  const tpp::fw::MethodDesc high{.id = 3, .name = "x.High", .features = 1ull << 63};
  const auto at = [&](const tpp::fw::MethodDesc& m, std::uint64_t granted) {
    return tpp::fw::FeatureCheck({.runner = runner, .method = m, .granted = granted});
  };
  EXPECT_EQ(at(free, 0), Rpc::Ok);
  EXPECT_EQ(at(fade, 0b010), Rpc::PermissionDenied);
  EXPECT_EQ(at(fade, 0b111), Rpc::Ok);
  EXPECT_EQ(at(high, 1ull << 63), Rpc::Ok);
  EXPECT_EQ(at(high, ~0ull >> 1), Rpc::PermissionDenied);
  EXPECT_STREQ(tpp::fw::kFeatureNotGranted, "feature not granted");
}

TEST(FeatureCheck, AServerReadsTheGrantedBitsAtEachCall) {
  sim::reset();
  tpp::fw::Runner runner;
  tpp::fw::Server<1> server({}, runner);
  ASSERT_EQ(server.use(tpp::fw::FeatureCheck), tpp::link::Status::Ok);
  const tpp::fw::MethodDesc fade{.id = 2, .name = "x.Fade", .features = 0b10};
  EXPECT_EQ(server.check(fade), Rpc::PermissionDenied);  // no grant: nothing granted
  std::uint64_t granted = 0b10;
  server.granted_by(granted);
  EXPECT_EQ(server.check(fade), Rpc::Ok);
  // A DeleteGrant. The server reads it through the pointer of granted_by, which the
  // analyser does not see.
  granted = 0;  // NOLINT(clang-analyzer-deadcode.DeadStores)
  EXPECT_EQ(server.check(fade), Rpc::PermissionDenied);
}

}  // namespace
