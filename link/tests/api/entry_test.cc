// The public entry points (api.md sections 2 and 6): the loop, publish, ping, call, cancel and reply; more in tests/messages, tests/setup and tests/calls.
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Link;

constexpr std::uint32_t kClosed = TPP_LINK_STATE_CLOSED;
constexpr std::uint32_t kHello = TPP_LINK_STATE_HELLO;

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

// functions.h (ABI 1.2): tpp_link_now_ms reads the last time given, and 0 after deinit; the rest of its tests is tests/calls/now_test.cc.
TEST(Entry, NowMsReadsTheLastTimeAndZeroAfterDeinit) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  EXPECT_EQ(tpp_link_now_ms(l), 0U);
  EXPECT_EQ(tpp_link_tick(l, 42), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_now_ms(l), 42U);
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_now_ms(l), 0U);  // the handle is stale: it reads like a link that was never entered
}

// api.md section 2 and functions.h: the loop functions are implemented. A CLOSED link receives and drops, ticks, and sends nothing.
TEST(Entry, LoopCallsGiveTheDocumentedResults) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  std::uint8_t unit[256] = {};  // holds the unit of set_mtu(244) below
  std::uint32_t len = 99;
  EXPECT_EQ(tpp_link_get_state(l), kClosed);
  EXPECT_EQ(tpp_link_next_deadline(l), TPP_LINK_NO_DEADLINE);
  EXPECT_EQ(tpp_link_receive(l, unit, 4, 0), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_tick(l, 5), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, &len, 5), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);  // nothing to send; *out_len is set to 0 before anything else, so a poll loop ends
  EXPECT_EQ(tpp_link_transport_up(l, 1, 10), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_get_state(l), kHello);
  EXPECT_EQ(tpp_link_transport_up(l, 2, 10), TPP_LINK_OK);  // from any state but CLOSED: ignored, OK
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, &len, 10), TPP_LINK_OK);
  EXPECT_TRUE(len > 0U && len <= 20U);  // the first HELLO
  EXPECT_EQ(tpp_link_next_deadline(l), 510U);  // the HELLO repeats 500 ms after it was taken (spec.md 8.2)
  EXPECT_EQ(tpp_link_close(l, 255, 11), TPP_LINK_OK);  // from HELLO the state is CLOSED at once
  EXPECT_EQ(tpp_link_get_state(l), kClosed);
  EXPECT_EQ(tpp_link_close(l, 0, 12), TPP_LINK_OK);  // vectors.md: close is OK in every state
  EXPECT_EQ(tpp_link_transport_down(l, 13), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_set_mtu(l, 244, 13), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_next_deadline(l), TPP_LINK_NO_DEADLINE);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, &len, 14), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
}

// publish and ping are implemented: on a closed link they answer NOT_OPEN (spec.md section 6.7); more in tests/messages and tests/setup.
TEST(Entry, PublishAndPingAnswerNotOpenOnAClosedLink) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link_publish_args pub = Publish();
  EXPECT_EQ(tpp_link_publish(link.get(), &pub, 0), TPP_LINK_E_NOT_OPEN);
  EXPECT_EQ(tpp_link_ping(link.get(), nullptr, nullptr, 0), TPP_LINK_E_NOT_OPEN);
}

// call, cancel and reply on a closed link (api.md section 6.1): a call is NOT_OPEN, nothing to cancel or answer (NOT_FOUND); the same in a callback (section 4, rule 5).
TEST(Entry, CallCancelAndReplyOnAClosedLink) {
  TPP_SKIP_WITHOUT_CALLS();
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  tpp_link_call_args call = Call();
  call.deadline_ms = 2097151;  // the largest deadline
  for (int in_callback = 0; in_callback < 2; ++in_callback) {
    l->session.flags = in_callback != 0 ? TPP_LINK_SF_IN_CALLBACK : 0;
    std::uint32_t call_id = 77;
    EXPECT_EQ(tpp_link_call(l, &call, &call_id, 0), TPP_LINK_E_NOT_OPEN);
    EXPECT_EQ(call_id, 0U);  // the id is 0 when the result is not OK (api.md section 2)
    EXPECT_EQ(tpp_link_cancel(l, 1, 0), TPP_LINK_E_NOT_FOUND);
    EXPECT_EQ(tpp_link_reply(l, 1, 16, nullptr, 0, 0), TPP_LINK_E_NOT_FOUND);  // status 16 is the largest
  }
  l->session.flags = 0;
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
  EXPECT_EQ(tpp_link_set_mtu(nullptr, 20, 0), TPP_LINK_E_INVALID_ARGUMENT);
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
  EXPECT_EQ(tpp_link_set_mtu(l, 19, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_set_mtu(l, 65536, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_poll_send(l, nullptr, sizeof unit, &len, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(len, 0U);
  EXPECT_EQ(tpp_link_poll_send(l, unit, 19, &len, 0), TPP_LINK_E_BUFFER_TOO_SMALL);  // the unit is 20 bytes
  EXPECT_EQ(tpp_link_poll_send(l, unit, 20, &len, 0), TPP_LINK_OK);  // a CLOSED link sends nothing: len is 0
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
  a.channel = 0;  // channel 0 is Link's
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.channel = 4;  // the default is 4 channels: 0..3
  EXPECT_EQ(tpp_link_publish(l, &a, 0), TPP_LINK_E_INVALID_ARGUMENT);
  a.channel = 3;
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
  a.struct_size = 4;
  EXPECT_EQ(tpp_link_call(l, &a, &id, 0), TPP_LINK_E_ABI_MISMATCH);
  EXPECT_EQ(tpp_link_reply(l, 1, -1, nullptr, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_reply(l, 1, 17, nullptr, 0, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_reply(l, 1, 0, nullptr, 3, 0), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Entry, CallbacksMayNotDriveTheLoops) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  std::uint8_t unit[64] = {};
  std::uint32_t len = 0;
  l->session.flags |= TPP_LINK_SF_IN_CALLBACK;
  EXPECT_EQ(tpp_link_transport_up(l, 1, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_transport_down(l, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_close(l, 0, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_receive(l, unit, 1, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_tick(l, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof unit, &len, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_E_BAD_STATE);
  l->session.flags = 0;  // publish, call, cancel, reply and ping are allowed in a callback: see the two tests above
}

TEST(Entry, TheClockIsRecordedAsTheLowAndHighWord) {
  Link link;
  ASSERT_TRUE(link.ok());
  EXPECT_EQ(tpp_link_tick(link.get(), 0x1'0000'0005ULL), TPP_LINK_OK);
  EXPECT_EQ(link.get()->session.now_lo, 5U);
  EXPECT_EQ(link.get()->session.now_hi, 1U);
}

}  // namespace
