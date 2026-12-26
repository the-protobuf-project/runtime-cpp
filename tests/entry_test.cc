// The public entry points: argument and ABI checks are real; the work behind them is a stub that answers UNSUPPORTED.
#include <cstdint>

#include "gtest/gtest.h"
#include "tests/support.h"
#include "tpp/link.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Link;

constexpr std::int32_t kStub = TPP_LINK_E_UNSUPPORTED;

tpp_link_publish_args Publish() {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 1;
  a.id = 32;
  return a;
}

tpp_link_call_args Call() {
  tpp_link_call_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 2;
  a.id = 33;
  a.deadline_ms = 1000;
  return a;
}

TEST(Entry, ValidCallsReachTheStubs) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  std::uint8_t unit[64] = {};
  std::uint32_t len = 99;
  std::uint32_t call_id = 0;
  const tpp_link_publish_args pub = Publish();
  const tpp_link_call_args call = Call();
  EXPECT_EQ(tpp_link_transport_up(l, 1, 0), kStub);
  EXPECT_EQ(tpp_link_transport_down(l, 0), kStub);
  EXPECT_EQ(tpp_link_close(l, 0, 0), kStub);
  EXPECT_EQ(tpp_link_close(l, 255, 0), kStub);
  EXPECT_EQ(tpp_link_set_mtu(l, 244), kStub);
  EXPECT_EQ(tpp_link_receive(l, unit, 4, 0), kStub);
  EXPECT_EQ(tpp_link_receive(l, nullptr, 0, 0), kStub);
  EXPECT_EQ(tpp_link_tick(l, 5), kStub);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, &len, 0), kStub);
  EXPECT_EQ(len, 0U);  // set to 0 before anything else, so a poll loop ends
  EXPECT_EQ(tpp_link_publish(l, &pub, 0), kStub);
  EXPECT_EQ(tpp_link_call(l, &call, &call_id, 0), kStub);
  EXPECT_EQ(tpp_link_cancel(l, 1, 0), kStub);
  EXPECT_EQ(tpp_link_reply(l, 1, 0, nullptr, 0, 0), kStub);
  EXPECT_EQ(tpp_link_reply(l, 1, 16, unit, 4, 0), kStub);
  EXPECT_EQ(tpp_link_ping(l, nullptr, nullptr, 0), kStub);
  EXPECT_EQ(tpp_link_next_deadline(l), TPP_LINK_NO_DEADLINE);
}

TEST(Entry, NullLinkIsInvalid) {
  std::uint8_t unit[64] = {};
  std::uint32_t len = 0;
  std::uint32_t call_id = 0;
  const tpp_link_publish_args pub = Publish();
  const tpp_link_call_args call = Call();
  EXPECT_EQ(tpp_link_transport_up(nullptr, 1, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_transport_down(nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_close(nullptr, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_set_mtu(nullptr, 20), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_receive(nullptr, unit, 1, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_tick(nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_poll_send(nullptr, unit, sizeof unit, &len, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_publish(nullptr, &pub, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_call(nullptr, &call, &call_id, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_cancel(nullptr, 1, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_reply(nullptr, 1, 0, nullptr, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_ping(nullptr, nullptr, nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_next_deadline(nullptr), TPP_LINK_NO_DEADLINE);
}

TEST(Entry, LoopArgumentsAreChecked) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  std::uint8_t unit[64] = {};
  std::uint32_t len = 7;
  EXPECT_EQ(tpp_link_transport_up(l, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);  // a nonce is never 0
  EXPECT_EQ(tpp_link_close(l, 256, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_receive(l, nullptr, 3, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_set_mtu(l, 19), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_set_mtu(l, 65536), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_poll_send(l, nullptr, sizeof unit, &len, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(len, 0U);
  EXPECT_EQ(tpp_link_poll_send(l, unit, 19, &len, 0), TPP_LINK_E_BUFFER_TOO_SMALL);  // the unit is 20 bytes
  EXPECT_EQ(tpp_link_poll_send(l, unit, 20, &len, 0), kStub);
}

TEST(Entry, PublishArgumentsAreChecked) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  tpp_link_publish_args a = Publish();
  EXPECT_EQ(tpp_link_publish(l, nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.struct_size = 16;
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_ABI_MISMATCH);
  a = Publish();
  a.abi_version = 0x00020000U;
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_ABI_MISMATCH);
  a = Publish();
  a.flags = 0x2U;  // an unknown flag
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a = Publish();
  a.flags = TPP_LINK_PUB_ACK;
  EXPECT_EQ(tpp_link_publish(l, &a, 0), kStub);
  a = Publish();
  a.channel = 0;  // channel 0 is Link's
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.channel = 4;  // the default is 4 channels: 0..3
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.channel = 3;
  EXPECT_EQ(tpp_link_publish(l, &a, 0), kStub);
  a.payload_len = 5;  // a length with no payload
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Entry, CallAndReplyArgumentsAreChecked) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  tpp_link_call_args a = Call();
  std::uint32_t id = 0;
  EXPECT_EQ(tpp_link_call(l, &a, nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.deadline_ms = 0;
  EXPECT_EQ(tpp_link_call(l, &a, &id, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.deadline_ms = 2097152;
  EXPECT_EQ(tpp_link_call(l, &a, &id, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.deadline_ms = 2097151;
  EXPECT_EQ(tpp_link_call(l, &a, &id, 0), kStub);
  a.struct_size = 4;
  EXPECT_EQ(tpp_link_call(l, &a, &id, 0), TPP_LINK_E_ABI_MISMATCH);
  EXPECT_EQ(tpp_link_reply(l, 1, -1, nullptr, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_reply(l, 1, 17, nullptr, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_reply(l, 1, 0, nullptr, 3, 0), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Entry, CallbacksMayQueueButNotDriveTheLoops) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  std::uint8_t unit[64] = {};
  std::uint32_t len = 0;
  const tpp_link_publish_args pub = Publish();
  l->session.flags |= TPP_LINK_SF_IN_CALLBACK;
  EXPECT_EQ(tpp_link_transport_up(l, 1, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_transport_down(l, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_close(l, 0, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_receive(l, unit, 1, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_tick(l, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, &len, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_publish(l, &pub, 0), kStub);  // allowed: it only queues
  EXPECT_EQ(tpp_link_cancel(l, 1, 0), kStub);
  EXPECT_EQ(tpp_link_reply(l, 1, 0, nullptr, 0, 0), kStub);
  EXPECT_EQ(tpp_link_ping(l, nullptr, nullptr, 0), kStub);
  l->session.flags = 0;
}

TEST(Entry, TheClockIsRecordedAsTheLowAndHighWord) {
  Link link;
  ASSERT_TRUE(link.ok());
  EXPECT_EQ(tpp_link_tick(link.get(), 0x1'0000'0005ULL), kStub);
  EXPECT_EQ(link.get()->session.now_lo, 5U);
  EXPECT_EQ(link.get()->session.now_hi, 1U);
}

}  // namespace
