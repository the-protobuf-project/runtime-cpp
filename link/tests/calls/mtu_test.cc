// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/mtu_test.cc tpp_link_set_mtu to a smaller size while a message
 * is in flight: its packets keep the packet size fixed when it started (spec.md
 * section 4.2), so when the usable size drops below it the message could never be sent
 * again: the session is lost with TPP_LINK_LOST_MTU (6). A larger size is used by the
 * messages that start afterwards. set_mtu takes the time like every entry point: it runs
 * the due timers first, and the loss is taken inside the call (the completions, then
 * SESSION_LOST, before it returns); inside a callback it is BAD_STATE.
 * @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kPayload(200, 0x5A);

// Publishes kPayload on channel 1, id 32, acknowledged or best effort; the result goes to
// *status.
std::int32_t Publish(CallRig& r, bool ack, std::int32_t* status = nullptr) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = kPayload.data();
  a.payload_len = static_cast<std::uint32_t>(kPayload.size());
  a.channel = 1;
  a.id = 32;
  a.flags = ack ? TPP_LINK_PUB_ACK : 0U;
  a.user = status;
  a.on_result = [](void* u, const tpp_link_result* res) {
    if (u != nullptr) {
      *static_cast<std::int32_t*>(u) = static_cast<std::int32_t>(res->status);
    }
  };
  return tpp_link_publish(r.l(), &a, r.now);
}

// The size of a unit given as hex, in bytes; 0 for "-".
std::size_t Size(const std::string& hex) {
  return hex == "-" ? 0U : hex.size() / 2U;
}

// An open link with the unit size 100.
struct Open100 : CallRig {
  Open100() {
    Open();
    EXPECT_EQ(tpp_link_set_mtu(l(), 100, now), TPP_LINK_OK);
  }
};

TEST(MtuShrink, BelowThePacketSizeOfAnAcknowledgedMessageInFlightLosesTheSession) {
  Open100 r;
  std::int32_t status = -1;
  ASSERT_EQ(Publish(r, true, &status), TPP_LINK_OK);
  EXPECT_EQ(Size(r.Tx()), 100U)
      << "the first packet fixes the packet size of the message";
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 99, r.now), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(status, TPP_LINK_STATUS_UNAVAILABLE) << "the completion of the publish";
  ASSERT_EQ(r.log.size(), 1U);
  EXPECT_EQ(r.log[0], "event 2 " + std::to_string(TPP_LINK_LOST_MTU))
      << "then SESSION_LOST with the new cause";
  EXPECT_EQ(TPP_LINK_LOST_MTU, 6);
}

TEST(MtuShrink, TheLossIsReportedBeforeSetMtuReturnsAndNothingIsLeftPending) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 20, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Logged("event 2 6"), 1U)
      << "SESSION_LOST with the cause MTU is reported inside the call";
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_NE(tpp_link_next_deadline(r.l()), r.now)
      << "no deferred loss is left that the next deadline would have to announce";
  EXPECT_NE(r.Tx(), "-") << "the unit taken now is the HELLO of the new attempt";
  EXPECT_EQ(r.Logged("event 2 6"), 1U) << "reported once";
}

TEST(MtuShrink, ABestEffortMessageUnderWayIsAffectedToo) {
  Open100 r;
  ASSERT_EQ(Publish(r, false), TPP_LINK_OK);
  EXPECT_EQ(Size(r.Tx()), 100U) << "the first fragment; the rest is not taken yet";
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 40, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Logged("event 2 6"), 1U);
  EXPECT_EQ(r.Logged("result"), 0U)
      << "a best-effort publish never reports a completion (spec.md section 8.7)";
}

TEST(MtuShrink, ToTheSamePacketSizeOrToAnyOnlyAfterTheMessageEndedIsNotALoss) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 100, r.now), TPP_LINK_OK)
      << "equal to the packet size: it still fits";
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_NE(tpp_link_next_deadline(r.l()), r.now) << "no loss is due";
  ASSERT_EQ(Publish(r, true), TPP_LINK_E_WOULD_BLOCK)
      << "the first message holds the channel";
}

TEST(MtuShrink, AMessageNotYetStartedUsesTheSmallerSize) {
  Open100 r;
  ASSERT_EQ(Publish(r, true),
            TPP_LINK_OK);  // queued, no packet taken: no packet size yet
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 40, r.now), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(Size(r.Tx()), 40U);
  EXPECT_EQ(r.Logged("event"), 0U);
}

TEST(MtuGrow, AMessageInFlightKeepsItsSizeAndTheNextOneUsesTheLarger) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);
  EXPECT_EQ(Size(r.Tx()), 100U);
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 244, r.now), TPP_LINK_OK);
  const std::size_t second = Size(r.Tx());
  EXPECT_GT(second, 0U);
  EXPECT_LE(second, 100U) << "the rest of the message keeps the size of its first packet";
  EXPECT_EQ(r.Rx("201000"), TPP_LINK_OK) << "its final ACK: channel 1, status OK, seq 0";
  EXPECT_EQ(Publish(r, true), TPP_LINK_OK) << "the channel is free again";
  EXPECT_GT(Size(r.Tx()), 100U)
      << "a message started after the unit grew uses the larger size";
}

TEST(MtuTime, TheDueTimersRunFirst) {
  Open100 r;
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(1, 32, 100, Bytes{1, 2, 3}, &id), TPP_LINK_OK);
  r.log.clear();
  r.now += 200;  // the deadline of 100 ms has passed; nothing entered the core since
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 244, r.now), TPP_LINK_OK);
  EXPECT_EQ(r.Logged("result " + std::to_string(TPP_LINK_STATUS_DEADLINE_EXCEEDED)), 1U)
      << "the timer ran inside set_mtu, before the size changed";
}

TEST(MtuTime, AnInvalidSizeStillRunsTheDueTimers) {
  Open100 r;
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(1, 32, 100, Bytes{1, 2, 3}, &id), TPP_LINK_OK);
  r.log.clear();
  r.now += 200;
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 19, r.now), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(r.Logged("result " + std::to_string(TPP_LINK_STATUS_DEADLINE_EXCEEDED)), 1U);
}

TEST(MtuTime, InsideACallbackItIsBadStateAndChangesNothing) {
  Open100 r;
  std::uint32_t id = 0;
  std::int32_t rc = 1;
  ASSERT_EQ(r.Call(1, 32, 1000, Bytes{1, 2, 3}, &id), TPP_LINK_OK);
  r.in_result = [&rc](CallRig& rig, const tpp_link_result&) {
    rc = tpp_link_set_mtu(rig.l(), 20, rig.now);
  };
  EXPECT_EQ(r.Cancel(id), TPP_LINK_OK);  // on_result runs inside the cancel
  EXPECT_EQ(rc, TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN))
      << "the refused call changed nothing";
  EXPECT_EQ(r.Logged("event"), 0U);
}

}  // namespace
}  // namespace tpp_test
