// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/jump_test.cc A clock step of 2^31 ms (24.9 days) or more
 * between two entry points makes every running timer due at the first entry point after
 * it (spec.md section 1): the 32-bit timers are stored as wrapping milliseconds, and one
 * overdue by that much (or by a whole number of 2^32 ms and a little) would read as not
 * yet due. The steps are 25, 50 and 75 days and 2^32 + 50 ms. Checked: the HELLO repeat,
 * the retransmission and the loss after its retries, the deadline of an issued call and
 * of a served one, and the reassembly timeout; and that tpp_link_next_deadline never
 * answers "no deadline" while a timer runs and never names a time before the entry
 * point's. @ingroup link_tests */
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"

namespace tpp_test {
namespace {

constexpr std::uint64_t kDay = 86400000ULL;
// 2^32 ms and 50 ms: the 32-bit distance of any timer from now wraps to something small.
constexpr std::uint64_t kWrapped = 4294967296ULL + 50ULL;

const Bytes kBody = {0x08, 0xD0, 0x0F};

// A publish with an acknowledgement on channel 1, id 32, no payload.
std::int32_t PublishAcked(CallRig& r) {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 1;
  a.id = 32;
  a.flags = TPP_LINK_PUB_ACK;
  return tpp_link_publish(r.l(), &a, r.now);
}

// The next deadline of a link whose timer runs: not "no deadline", and not before the
// entry point's now.
void ExpectRunning(CallRig& r, const char* what) {
  const std::uint64_t next = tpp_link_next_deadline(r.l());
  ASSERT_NE(next, TPP_LINK_NO_DEADLINE) << what << ": a timer runs";
  EXPECT_GE(next, r.now) << what << ": not in the past";
}

/// A test of how far the clock jumps (the parameter, in ms).
class Jump : public ::testing::TestWithParam<std::uint64_t> {};

TEST_P(Jump, TheHelloRepeatFiresAtTheFirstEntryPointAndKeepsItsInterval) {
  CallRig r;
  ASSERT_EQ(tpp_link_transport_up(r.l(), 0x11223344U, r.now), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-") << "the first HELLO";
  ExpectRunning(r, "before the step");
  r.At(r.now + GetParam());
  EXPECT_NE(r.Tx(), "-") << "the HELLO repeat of the timer, " << GetParam() << " ms late";
  ExpectRunning(r, "after the step");
  for (int i = 0; i < 3; ++i) {  // and the repeat goes on at its own pace
    const std::uint64_t next = tpp_link_next_deadline(r.l());
    r.At(next - 1);
    EXPECT_EQ(r.Tx(), "-") << "one ms before the next repeat";
    r.At(next);
    EXPECT_NE(r.Tx(), "-");
    ExpectRunning(r, "the following repeat");
  }
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
}

TEST_P(Jump, TheRetransmissionFiresAndTheLossFollowsAfterTheRetries) {
  CallRig r;  // both sides RELIABLE: 2000 ms, then 4000 ms, then 8000 ms, and the session
              // is lost at the third expiry
  r.Open();
  ASSERT_EQ(PublishAcked(r), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  ExpectRunning(r, "before the step");
  r.At(r.now + GetParam());
  EXPECT_COUNT(r, retransmits, 0U) << "the packet is sent again when it is taken";
  EXPECT_NE(r.Tx(), "-") << "the first retransmission, at the first entry point";
  EXPECT_COUNT(r, retransmits, 1U);
  ExpectRunning(r, "after the first retransmission");
  EXPECT_EQ(tpp_link_next_deadline(r.l()), r.now + 4000) << "the timeout doubled";
  const std::uint64_t t1 = r.now;
  r.At(t1 + 3999);
  EXPECT_EQ(r.Tx(), "-");
  r.At(t1 + 4000);
  EXPECT_NE(r.Tx(), "-") << "the second retransmission";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), r.now + 8000);
  r.At(t1 + 4000 + 7999);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  r.log.clear();
  r.At(t1 + 4000 + 8000);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO))
      << "the retries are used up: the session is lost";
  EXPECT_EQ(r.Logged("event"), 1U) << "EV_LOST";
}

TEST_P(Jump, TheDeadlineOfAnIssuedCallPassesAtTheFirstEntryPoint) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  ASSERT_EQ(r.Call(2, 33, 60000, kBody, &id), TPP_LINK_OK);  // the REQUEST is never taken
  ExpectRunning(r, "before the step");
  r.At(r.now + GetParam());
  EXPECT_EQ(r.log, std::vector<std::string>{"result 4 call 1"})
      << "DEADLINE_EXCEEDED, " << GetParam() << " ms late";
  EXPECT_COUNT(r, calls_expired, 1U);
  EXPECT_EQ(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE)
      << "no timer runs any more";
  EXPECT_EQ(r.Tx(), "-");
}

TEST_P(Jump, TheDeadlineOfAServedCallPassesAtTheFirstEntryPoint) {
  CallRig r;
  r.Open();
  ASSERT_EQ(r.Rx("1221002101006408D00F"),
            TPP_LINK_OK);  // REQUEST, call 1, deadline 100 ms from delivery
  ASSERT_EQ(r.log, std::vector<std::string>{"request 1"});
  ExpectRunning(r, "before the step");
  r.At(r.now + GetParam());
  EXPECT_EQ(r.Logged("event"), 1U) << "CALL_EXPIRED";
  EXPECT_COUNT(r, calls_expired, 1U);
  EXPECT_EQ(r.Reply(1, 0, kBody), TPP_LINK_E_NOT_FOUND)
      << "the entry was freed by the deadline";
}

TEST_P(Jump, TheReassemblyInProgressTimesOutAtTheFirstEntryPoint) {
  CallRig r;
  r.Open();
  ASSERT_EQ(r.Rx("1310000005"
                 "20AABB"),
            TPP_LINK_OK);  // the first fragment of a message on channel 1
  ExpectRunning(r, "before the step");
  r.At(r.now + GetParam());
  EXPECT_EQ(tpp_link_next_deadline(r.l()), TPP_LINK_NO_DEADLINE)
      << "the slot was freed: no timer runs any more";
  ASSERT_EQ(r.Rx("13100002CCDD"), TPP_LINK_OK);  // the slot is gone: BUSY
  EXPECT_EQ(r.Tx(), "201100");
  EXPECT_COUNT(r, refused_busy, 1U);
}

// NOLINTNEXTLINE(misc-const-correctness): a variable inside the macro
INSTANTIATE_TEST_SUITE_P(Ms, Jump,
                         ::testing::Values(25 * kDay, 50 * kDay, 75 * kDay, kWrapped));

}  // namespace
}  // namespace tpp_test
