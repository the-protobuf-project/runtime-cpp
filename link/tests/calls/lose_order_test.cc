// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/lose_order_test.cc Session loss (spec.md section 8.7, api.md
 * section 4 rule 5): every table is cleared before the first completion or event of the
 * loss is reported. From any callback of a loss, for each of the seven causes: reply()
 * answers NOT_FOUND (the served call is gone), a publish, a call and a ping answer
 * NOT_OPEN, and the state has left OPEN. After the entry point returns no timer of the
 * old session runs: the only deadlines are those of the new state (the HELLO repeat of
 * 500, 1000, 2000, 4000, 4000 ms in HELLO, none in CLOSED). @ingroup link_tests */
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/calls/lose_order_rig.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

TEST(LossOrder, TransportDown) {
  CallRig r;
  BusyOpen(r);
  std::vector<Probe> probes;
  Spy(r, &probes);
  EXPECT_EQ(tpp_link_transport_down(r.l(), r.now), TPP_LINK_OK);
  ExpectEmptyWorld(probes, 4);
  ExpectOnlyNewTimers(r, true);
}

TEST(LossOrder, LocalClose) {
  CallRig r;
  BusyOpen(r);
  std::vector<Probe> probes;
  Spy(r, &probes);
  EXPECT_EQ(tpp_link_close(r.l(), 0, r.now), TPP_LINK_OK);
  ExpectEmptyWorld(probes,
                   3);  // the call, the publish and the PING complete; there is no event
  EXPECT_NE(r.Tx(), "-") << "the CLOSE";
  ExpectOnlyNewTimers(r, true);
}

TEST(LossOrder, CloseReceived) {
  CallRig r;
  BusyOpen(r);
  std::vector<Probe> probes;
  Spy(r, &probes);
  EXPECT_EQ(r.Rx("10020000"), TPP_LINK_OK);
  ExpectEmptyWorld(probes, 4);
  ExpectOnlyNewTimers(r, false);
}

TEST(LossOrder, PeerRestart) {
  CallRig r;
  BusyOpen(r);
  std::vector<Probe> probes;
  Spy(r, &probes);
  EXPECT_EQ(r.Rx("0111D5C3B2A144332211F400000104010300"),
            TPP_LINK_OK);  // a new peer nonce that echoes mine
  EXPECT_EQ(r.Logged("event 2 3"), 1U);
  ExpectEmptyWorld(probes, 4);
  ExpectOnlyNewTimers(r, false);
}

TEST(LossOrder, Mtu) {
  CallRig r(0, 100);
  BusyOpen(r);
  std::vector<Probe> probes;
  Spy(r, &probes);
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 100, r.now), TPP_LINK_OK);
  EXPECT_EQ(probes.size(), 0U) << "the same size loses nothing";
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 20, r.now),
            TPP_LINK_OK);  // the messages in flight use packets of 100
  EXPECT_EQ(r.Logged("event 2 6"), 1U);
  ExpectEmptyWorld(probes, 4);
  ExpectOnlyNewTimers(r, false);
}

TEST(LossOrder, Retries) {
  CallRig r;
  BusyOpen(r);
  std::vector<Probe> probes;
  Spy(r, &probes);
  for (int i = 0; i < 400 && r.Logged("event 2 1") == 0; ++i) {
    const std::uint64_t d = tpp_link_next_deadline(r.l());
    ASSERT_NE(d, TPP_LINK_NO_DEADLINE);
    r.At(d);
    if (r.Logged("event 2 1") == 0) {
      (void)r.Tx();  // the packets that are due: the retransmissions
    }
  }
  ASSERT_EQ(r.Logged("event 2 1"), 1U) << "RETRIES";
  ExpectEmptyWorld(probes, 4);
  ExpectOnlyNewTimers(r, false);
}

TEST(LossOrder, SetupTimeout) {
  CallRig r;
  r.OpenUnacked();  // the peer's SETUP is processed, mine has no final ACK: the side
                    // receives, so a call can be served
  ASSERT_EQ(r.Rx(kServed), TPP_LINK_OK);
  ASSERT_EQ(r.Tx(), "201000");
  r.log.clear();
  std::vector<Probe> probes;
  Spy(r, &probes);
  r.At(r.now + 10000);
  ASSERT_EQ(r.Logged("event 2 5"), 1U) << "SETUP_TIMEOUT";
  ExpectEmptyWorld(probes, 1);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  ExpectOnlyNewTimers(r, false);
}

}  // namespace
}  // namespace tpp_test
