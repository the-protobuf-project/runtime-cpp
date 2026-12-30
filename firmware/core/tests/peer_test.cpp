// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/peer_test.cpp peer_test.cpp: Runner::check_peer: a program
 * with no output that needs the link still hears, within a bounded time, of a peer that
 * is gone without a word. @ingroup fw_core */
#include "rig.hpp"

using tpp::fw::Life;
using tpp_fw_test::Rig;
namespace sim = tpp::fw::sim;

namespace {

TEST(Peer, ASilentPeerIsFoundAndTheApplicationHearsOfIt) {
  sim::reset();
  Rig<> r;
  r.runner.check_peer(true);
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  r.RunFor(60000);
  EXPECT_EQ(r.app.lost_runs, 0);  // a peer that answers is not lost
  const std::uint64_t silent_at = r.now;
  for (std::uint32_t i = 0; i < 60000 && r.app.lost_runs == 0; ++i, ++r.now) {
    r.runner.run_due(r.now);  // the host is not pumped: it answers nothing
  }
  EXPECT_EQ(r.app.lost_runs, 1);
  EXPECT_EQ(r.runner.life(), Life::LinkLost);
  EXPECT_LE(r.now - silent_at, 16000u);  // a PING within 2.5 s, then Link's retries
}

TEST(Peer, WithoutTheQuestionASilentPeerIsNotNoticed) {
  sim::reset();
  Rig<> r;
  ASSERT_TRUE(r.Start());
  ASSERT_TRUE(r.RunOpen());
  for (std::uint32_t i = 0; i < 60000; ++i, ++r.now) {
    r.runner.run_due(r.now);
  }
  EXPECT_EQ(r.app.lost_runs, 0);
}

}  // namespace
