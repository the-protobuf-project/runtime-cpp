// tpp_link_set_mtu to a smaller size while a message is in flight: its packets keep the packet size fixed when it started (spec.md section 4.2), so
// when the usable size drops below it the message could never be sent again: the session is lost with TPP_LINK_LOST_MTU (6). A larger size is used
// by the messages that start afterwards. set_mtu runs no callback: the loss is taken at the next entry point, and next_deadline says it is due.
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "tests/calls/rig.h"

namespace tpp_test {
namespace {

const Bytes kPayload(200, 0x5A);

// Publishes kPayload on channel 1, id 32, acknowledged or best effort; the result goes to *status.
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
    if (u != nullptr) *static_cast<std::int32_t*>(u) = static_cast<std::int32_t>(res->status);
  };
  return tpp_link_publish(r.l(), &a, r.now);
}

// The size of a unit given as hex, in bytes; 0 for "-".
std::size_t Size(const std::string& hex) { return hex == "-" ? 0U : hex.size() / 2U; }

// An open link with the unit size 100.
struct Open100 : CallRig {
  Open100() {
    Open();
    EXPECT_EQ(tpp_link_set_mtu(l(), 100), TPP_LINK_OK);
  }
};

TEST(MtuShrink, BelowThePacketSizeOfAnAcknowledgedMessageInFlightLosesTheSession) {
  Open100 r;
  std::int32_t status = -1;
  ASSERT_EQ(Publish(r, true, &status), TPP_LINK_OK);
  EXPECT_EQ(Size(r.Tx()), 100U) << "the first packet fixes the packet size of the message";
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 99), TPP_LINK_OK);
  EXPECT_TRUE(r.log.empty()) << "set_mtu runs no callback";
  EXPECT_EQ(tpp_link_next_deadline(r.l()), r.now) << "the loss is due now";
  r.At(r.now);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(status, TPP_LINK_STATUS_UNAVAILABLE) << "the completion of the publish";
  ASSERT_EQ(r.log.size(), 1U);
  EXPECT_EQ(r.log[0], "event 2 " + std::to_string(TPP_LINK_LOST_MTU)) << "then SESSION_LOST with the new cause";
  EXPECT_EQ(TPP_LINK_LOST_MTU, 6);
}

TEST(MtuShrink, TheLossIsTakenAtTheNextEntryPointWhicheverItIs) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 20), TPP_LINK_OK);
  EXPECT_NE(r.Tx(), "-") << "the session is lost before the unit is taken: it is the HELLO of the new attempt";
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_EQ(r.Logged("event 2 6"), 1U);
}

TEST(MtuShrink, ABestEffortMessageUnderWayIsAffectedToo) {
  Open100 r;
  ASSERT_EQ(Publish(r, false), TPP_LINK_OK);
  EXPECT_EQ(Size(r.Tx()), 100U) << "the first fragment; the rest is not taken yet";
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 40), TPP_LINK_OK);
  r.At(r.now);
  EXPECT_EQ(r.Logged("event 2 6"), 1U);
}

TEST(MtuShrink, ToTheSamePacketSizeOrToAnyOnlyAfterTheMessageEndedIsNotALoss) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);
  ASSERT_NE(r.Tx(), "-");
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 100), TPP_LINK_OK) << "equal to the packet size: it still fits";
  r.At(r.now);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_NE(tpp_link_next_deadline(r.l()), r.now) << "no loss is due";
  ASSERT_EQ(Publish(r, true), TPP_LINK_E_WOULD_BLOCK) << "the first message holds the channel";
}

TEST(MtuShrink, AMessageNotYetStartedUsesTheSmallerSize) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);  // queued, no packet taken: no packet size yet
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 40), TPP_LINK_OK);
  r.At(r.now);
  EXPECT_EQ(tpp_link_get_state(r.l()), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(Size(r.Tx()), 40U);
  EXPECT_EQ(r.Logged("event"), 0U);
}

TEST(MtuGrow, AMessageInFlightKeepsItsSizeAndTheNextOneUsesTheLarger) {
  Open100 r;
  ASSERT_EQ(Publish(r, true), TPP_LINK_OK);
  EXPECT_EQ(Size(r.Tx()), 100U);
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 244), TPP_LINK_OK);
  r.At(r.now);
  const std::size_t second = Size(r.Tx());
  EXPECT_GT(second, 0U);
  EXPECT_LE(second, 100U) << "the rest of the message keeps the size of its first packet";
  EXPECT_EQ(r.Rx("201000"), TPP_LINK_OK) << "its final ACK: channel 1, status OK, seq 0";
  EXPECT_EQ(Publish(r, true), TPP_LINK_OK) << "the channel is free again";
  EXPECT_GT(Size(r.Tx()), 100U) << "a message started after the unit grew uses the larger size";
}

}  // namespace
}  // namespace tpp_test
