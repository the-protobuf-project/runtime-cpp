// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/selftest/runner_selftest2.cc More self-tests of the runner:
 * results, call ids, handlers, nonces, ignored events, macros, bounds, function cases
 * (the clock is in runner_selftest3.cc). @ingroup link_tests */
#include "gtest/gtest.h"
#include "link/tests/vectors/selftest/selftest_util.h"

namespace linkvec {
namespace {

TEST(RunnerSelf2, ResultAndCallIdAreChecked) {
  fake::Reset();
  fake::Instance().result["publish"] = TPP_LINK_E_WOULD_BLOCK;
  fake::Instance().next_call_id = 7;
  EXPECT_TRUE(Has(Failed("case p\n  publish ch=1 id=33 ack=0 payload=01 -> OK\nend\n"),
                  "tpp_link_publish: expected OK(0), actual WOULD_BLOCK(-1)"));
  EXPECT_TRUE(
      Passed("case p\n  publish ch=1 id=33 ack=0 payload=- -> WOULD_BLOCK\nend\n"));
  EXPECT_TRUE(
      Has(Failed("case c\n  call ch=1 id=33 deadline=100 payload=01 -> OK call=1\nend\n"),
          "call id: expected 1, actual 7"));
  fake::Reset();
  fake::Instance().next_call_id = 7;
  EXPECT_TRUE(
      Passed("case c\n  call ch=1 id=33 deadline=100 payload=01 -> OK call=7\nend\n"));
}

TEST(RunnerSelf2, GotChecksEveryKeyWritten) {
  fake::Reset();
  EXPECT_TRUE(Has(Failed("case g\n  got event CAN_SEND\nend\n"),
                  "expected a callback, but none was recorded"));
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "receive") {
      (void)fake::EmitMessage(1, 33, 1, {1, 2});
    }
  };
  const std::string head = "case g\n  rx 00\n";
  EXPECT_TRUE(Passed(head + "  got message ch=1 id=33 ack=1 payload=0102\nend\n"));
  EXPECT_TRUE(Passed(head + "  got message id=33\nend\n"));
  const std::string m =
      Failed(head + "  got message ch=1 id=34 ack=1 payload=0103\nend\n");
  EXPECT_TRUE(Has(m, "id: expected 34, actual 33"));
  EXPECT_TRUE(Has(m, "payload: expected 0103, actual 0102"));
  EXPECT_TRUE(Has(m, "(actual callback: message ch=1 id=33 ack=1 payload=0102)"));
  EXPECT_TRUE(Has(Failed(head + "  got event OPEN\nend\n"), "another kind"));
}

TEST(RunnerSelf2, CallbacksAreTakenOldestFirst) {
  fake::Reset();
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "receive") {
      fake::EmitEvent(TPP_LINK_EV_NAMES_DIFFER, 0);
      fake::EmitEvent(TPP_LINK_EV_LOST, TPP_LINK_LOST_CLOSE);
    }
  };
  EXPECT_TRUE(
      Passed("case o\n  rx 00\n  got event NAMES_DIFFER\n  got event SESSION_LOST "
             "arg=CLOSE_RECEIVED\nend\n"));
  const std::string m = Failed(
      "case o\n  rx 00\n  got event SESSION_LOST\n  got event NAMES_DIFFER\nend\n");
  EXPECT_TRUE(Has(m, "event: expected SESSION_LOST, actual NAMES_DIFFER"));
  EXPECT_TRUE(Has(Failed("case o\n  rx 00\n  got event NAMES_DIFFER\n  got event "
                         "SESSION_LOST arg=RETRIES\nend\n"),
                  "arg: expected RETRIES, actual CLOSE_RECEIVED"));
}

TEST(RunnerSelf2, ReplyInsideTheHandlerAndItsResult) {
  fake::Reset();
  std::int32_t returned = 99;
  fake::Instance().on_call = [&returned](const std::string& name, const Bytes&) {
    if (name == "receive") {
      returned = fake::EmitRequest(2, 33, 1, 5000, {8, 0xD0, 0x0F});
    }
  };
  EXPECT_TRUE(
      Passed("case r\n  on_request reply status=0 payload=08D00F -> BUSY\n  rx 00\n"
             "  got request ch=2 id=33 call=1 deadline=5000 payload=08D00F\nend\n"));
  EXPECT_EQ(returned, TPP_LINK_E_BUSY);
  EXPECT_EQ(fake::Instance().log.back(), "reply 08D00F");
  fake::Instance().result["reply"] = TPP_LINK_E_NOT_FOUND;
  EXPECT_TRUE(Has(
      Failed("case r\n  on_request reply status=0 payload=08D00F -> OK\n  rx 00\nend\n"),
      "reply must be accepted"));
}

// MALFORMED of on_message and on_request reaches the core as TPP_LINK_E_INVALID_ARGUMENT
// (api.md 6.1, Handler results).
TEST(RunnerSelf2, MalformedIsTheHandlerResultInvalidArgument) {
  fake::Reset();
  std::int32_t from_message = 99;
  std::int32_t from_request = 99;
  fake::Instance().on_call = [&from_message, &from_request](const std::string& name,
                                                            const Bytes&) {
    if (name == "receive") {
      from_message = fake::EmitMessage(1, 33, 1, {1});
      from_request = fake::EmitRequest(2, 34, 1, 5000, {2});
    }
  };
  const std::string tail = "  rx 00\n  got message ch=1\n  got request ch=2\nend\n";
  EXPECT_TRUE(
      Passed("case m\n  on_message -> MALFORMED\n  on_request -> MALFORMED\n" + tail));
  EXPECT_EQ(from_message, TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(from_request, TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(
      Passed("case m\n  on_message -> OK\n  on_request reply status=0 payload=02 -> "
             "MALFORMED\n" +
             tail));
  EXPECT_EQ(from_message, TPP_LINK_OK);
  EXPECT_EQ(from_request, TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(fake::Instance().log.back(), "reply 02");
  EXPECT_TRUE(Passed("case m\n  on_message -> INVALID_ARGUMENT\n" + tail));
  EXPECT_EQ(from_message, TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(RunText("case m\n  publish ch=1 id=33 ack=0 payload=- -> MALFORMED\nend\n")
                  .empty());  // not a parsed case
}

TEST(RunnerSelf2, NonceQueueAndIgnoredEvents) {
  fake::Reset();
  std::vector<std::uint32_t> asked;
  fake::Instance().on_call = [&asked](const std::string& name, const Bytes&) {
    if (name == "up") {
      asked.push_back(fake::AskNonce());
      asked.push_back(fake::AskNonce());
    }
  };
  EXPECT_TRUE(Passed("case n\n  nonce 0000000A\n  nonce 0000000B\n  up 00000001\nend\n"));
  EXPECT_EQ(asked.size(), 2u);
  EXPECT_EQ(asked[0], 10u);
  EXPECT_EQ(asked[1], 11u);
  EXPECT_TRUE(Has(Failed("case n\n  nonce 0000000A\n  up 00000001\nend\n"),
                  "queue ('nonce' steps) is empty"));
  fake::Instance().on_call = [](const std::string& name, const Bytes&) {
    if (name == "tick") {
      fake::EmitEvent(TPP_LINK_EV_CAN_SEND, 0);
    }
  };
  EXPECT_TRUE(Passed("case i\n  ignore event CAN_SEND\n  now 5\nend\n"));
  EXPECT_FALSE(Passed("case i\n  now 5\nend\n"));
}

TEST(RunnerSelf2, FailureInAMacroNamesTheRun) {
  fake::Reset();
  const std::string m = Failed("macro m\n  tx AA\nend\ncase c\n  run m\nend\n");
  EXPECT_TRUE(Has(m, "demo.linkvec:3:"));
  EXPECT_TRUE(Has(m, "macro m run at line 6"));
}

TEST(RunnerSelf2, BadPollSendIsReportedNotFollowed) {
  fake::Reset();
  fake::Instance().tx.push_back({1, 2, 3});
  fake::Instance().tx_too_long = true;
  EXPECT_TRUE(Has(Failed("case b\n  tx 010203\nend\n"), "is above the buffer size"));
  fake::Reset();
  fake::Instance().tx.push_back({1, 2, 3});
  fake::Instance().tx_overrun = true;
  EXPECT_TRUE(Has(Failed("case b\n  tx 010203\nend\n"), "wrote beyond the buffer"));
}

TEST(RunnerSelf2, DriverFiltersByNameAndCountsFailures) {
  fake::Reset();
  File f;
  ParseError e;
  ASSERT_TRUE(ParseText("linkvec 1\ncase a\n  tx -\nend\ncase b\n  tx AA\nend\n",
                        "d.linkvec", &f, &e));
  EXPECT_EQ(RunCases(f, "", fake::FakeFrame()).size(), 2u);
  EXPECT_EQ(RunCases(f, "b", fake::FakeFrame()).size(), 1u);
  EXPECT_EQ(RunCases(f, "zz", fake::FakeFrame()).size(), 0u);
  std::FILE* out = std::tmpfile();
  ASSERT_TRUE(out != nullptr);
  EXPECT_EQ(Report("d.linkvec", RunCases(f, "", fake::FakeFrame()), out), 1);
  std::fclose(out);
}

}  // namespace
}  // namespace linkvec
