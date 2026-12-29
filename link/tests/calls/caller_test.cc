/** @file link/tests/calls/caller_test.cc The caller side of calls (spec.md sections 6.7, 7.3 to 7.5 and 14.4): numbering, the local results and their order, the mapping of every
 * refusal, REPLY, cancel and the deadline, and what a callback may call. @ingroup link_tests */
#include <cstdint>
#include <string>

#include "gtest/gtest.h"
#include "link/tests/calls/rig.h"
#include "tpp/link/core/state.h"

namespace tpp_test {
namespace {

const Bytes kBody = {0x08, 0xD0, 0x0F};

// A final ACK of channel ch with status and seq (both below 16 and 256).
std::string Ack(std::uint32_t ch, std::uint32_t status, std::uint32_t seq) {
  static const char* d = "0123456789ABCDEF";
  std::string s = "20";
  s += d[ch];
  s += d[status];
  s += d[(seq >> 4) & 15U];
  s += d[seq & 15U];
  return s;
}

TEST(Caller, NumbersCountUpSkipZeroAndEveryOpenId) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  r.l()->session.next_call_id = 65535;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 65535U);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 1U) << "0 is skipped";
  (void)r.Tx();  // the REQUESTs are taken and acknowledged: their slots are free, the entries still taken
  (void)r.Tx();
  EXPECT_EQ(r.Rx("201000"), TPP_LINK_OK);
  EXPECT_EQ(r.Rx("202000"), TPP_LINK_OK);
  r.l()->session.next_call_id = 65535;
  EXPECT_EQ(r.Call(3, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 2U) << "65535 and 1 are still open";
}

TEST(Caller, ARefusedCallTakesNeitherAnEntryNorANumber) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_E_WOULD_BLOCK) << "the REQUEST holds the channel";
  EXPECT_COUNT(r, would_block, 1U);
  EXPECT_EQ(r.Tx(), "122100210100882708D00F");
  EXPECT_EQ(r.Rx(Ack(2, 0, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.log, std::vector<std::string>{"event 3 0"}) << "CAN_SEND once, the call held the channel only until its REQUEST was acknowledged";
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 2U);
}

TEST(Caller, AFullTableIsWouldBlockAndTheCompletionComesBeforeCanSend) {
  CallRig r(1);
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "121100210100882708D00F");
  EXPECT_EQ(r.Rx(Ack(1, 0, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(r.Rx("12120001000008D00F"), TPP_LINK_OK);  // the REPLY of call 1
  const std::vector<std::string> want = {"result 0 call 1", "event 3 0"};
  EXPECT_EQ(r.log, want);
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
}

TEST(Caller, LocalResultsComeInTheOrderOfSection67) {
  CallRig r;
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(1, 99, 5000, kBody, &id), TPP_LINK_E_NOT_OPEN) << "closed: before the unusable id";
  r.Open();
  EXPECT_EQ(r.Call(1, 99, 5000, Bytes(300, 1), &id), TPP_LINK_E_UNKNOWN_ID) << "before TOO_LARGE";
  EXPECT_EQ(r.Call(1, 33, 5000, Bytes(257, 1), &id), TPP_LINK_E_TOO_LARGE) << "the peer's max_message is 256";
  EXPECT_EQ(r.Call(1, 33, 0, kBody, &id), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(r.Call(1, 33, 2097152, kBody, &id), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(r.Call(0, 33, 5000, kBody, &id), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_COUNT(r, would_block, 0U);
  EXPECT_EQ(r.Call(1, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 1U) << "no rejected call used a number";
}

TEST(Caller, EveryRefusalOfTheRequestHasItsCallStatus) {
  struct Row {
    std::uint32_t ack, rpc;
  };
  const Row rows[] = {{3, 12}, {6, 12}, {4, 12}, {2, 3}, {7, 3}, {5, 9}, {8, 13}, {15, 13}};  // spec.md section 7.5
  CallRig r;
  r.Open();
  std::uint32_t seq = 0;
  for (const Row& row : rows) {
    std::uint32_t id = 0;
    EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
    (void)r.Tx();  // the REQUEST
    r.log.clear();
    EXPECT_EQ(r.Rx(Ack(2, row.ack, seq)), TPP_LINK_OK);
    ASSERT_GE(r.log.size(), 1U) << "ack " << row.ack;
    EXPECT_EQ(r.log[0], "result " + std::to_string(row.rpc) + " call " + std::to_string(id)) << "ack " << row.ack;
    EXPECT_EQ(r.Tx(), "-") << "no CANCEL after a refusal";
    ++seq;
  }
}

TEST(Caller, TheErrorDetailOfAReplyReachesTheApplication) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  (void)r.Tx();
  EXPECT_EQ(r.Rx(Ack(2, 0, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.Rx("12220001000500ABCD"), TPP_LINK_OK);  // call 1, status 5, detail 00 AB CD
  EXPECT_EQ(r.log.size(), 1U);
  EXPECT_EQ(r.log[0], "result 5 call 1");
  EXPECT_EQ(r.result_payload, "00ABCD");
}

TEST(Caller, CancelCompletesAtOnceAndTheCancelFollowsTheRequestsAck) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "122100210100882708D00F");
  EXPECT_EQ(r.Cancel(id), TPP_LINK_OK);
  EXPECT_EQ(r.Cancel(id), TPP_LINK_OK) << "Cancelling: OK, no effect";
  EXPECT_EQ(r.Cancel(77), TPP_LINK_E_NOT_FOUND);
  EXPECT_EQ(r.log, std::vector<std::string>{"result 1 call 1"});
  EXPECT_EQ(r.Tx(), "-") << "the CANCEL waits for the final ACK of the REQUEST";
  EXPECT_EQ(r.Rx(Ack(2, 0, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1223010100");
  EXPECT_EQ(r.Rx(Ack(2, 0, 1)), TPP_LINK_OK);
  EXPECT_EQ(r.Cancel(id), TPP_LINK_E_NOT_FOUND) << "freed";
  EXPECT_EQ(r.log.size(), 1U) << "no completion twice";
}

TEST(Caller, TheDeadlineCompletesOnceAndLateReplyIsAnsweredOk) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 100, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(r.Tx(), "1221002101006408D00F");
  EXPECT_EQ(r.Rx(Ack(2, 0, 0)), TPP_LINK_OK);
  r.At(1099);
  EXPECT_TRUE(r.log.empty());
  r.At(1100);
  EXPECT_EQ(r.log, std::vector<std::string>{"result 4 call 1"});
  EXPECT_COUNT(r, calls_expired, 1U);
  EXPECT_EQ(r.Tx(), "1223010100");
  EXPECT_EQ(r.Rx("12220001000000"), TPP_LINK_OK);  // a REPLY that crossed the CANCEL
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.log.size(), 1U) << "dropped";
}

TEST(Caller, AReplyBeforeTheRequestsAckLeavesAnInvisibleEntryUntilThatAck) {
  CallRig r(1);
  r.Open();
  std::uint32_t id = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  (void)r.Tx();
  EXPECT_EQ(r.Rx("12220001000008D00F"), TPP_LINK_OK);
  EXPECT_EQ(r.log, std::vector<std::string>{"result 0 call 1"});
  EXPECT_EQ(r.Cancel(id), TPP_LINK_E_NOT_FOUND) << "Replied: the call is complete";
  EXPECT_EQ(r.Call(3, 33, 5000, kBody, &id), TPP_LINK_E_WOULD_BLOCK) << "the entry is still taken";
  EXPECT_EQ(r.Rx(Ack(2, 0, 0)), TPP_LINK_OK);
  EXPECT_EQ(r.Call(3, 33, 5000, kBody, &id), TPP_LINK_OK);
  EXPECT_EQ(id, 2U);
}

TEST(Caller, AResultCallbackMayIssueAndCancelCalls) {
  CallRig r;
  r.Open();
  std::uint32_t id = 0;
  std::int32_t again = 99, cancel = 99;
  std::uint32_t second = 0;
  EXPECT_EQ(r.Call(2, 33, 5000, kBody, &id), TPP_LINK_OK);
  (void)r.Tx();
  EXPECT_EQ(r.Rx(Ack(2, 0, 0)), TPP_LINK_OK);
  bool done = false;
  r.in_result = [&](CallRig& g, const tpp_link_result&) {
    if (done) return;
    done = true;
    again = g.Call(3, 34, 5000, kBody, &second);
    cancel = g.Cancel(second);
  };
  EXPECT_EQ(r.Rx("12220001000008D00F"), TPP_LINK_OK);
  EXPECT_EQ(again, TPP_LINK_OK);
  EXPECT_EQ(cancel, TPP_LINK_OK);
  EXPECT_EQ(second, 2U);
  const std::vector<std::string> want = {"result 0 call 1", "result 1 call 2"};
  EXPECT_EQ(r.log, want);
  EXPECT_EQ(r.Tx(), "202000");
  EXPECT_EQ(r.Tx(), "-") << "the REQUEST of call 2 was dropped before it was taken";
}

}  // namespace
}  // namespace tpp_test
