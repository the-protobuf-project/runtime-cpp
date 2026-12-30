// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/server_test.cpp
 * @brief The rule of LifeCheck in each life state, and the chain of a Server without a
 * link.
 *
 * LifeCheck must give the answer AppBase::answer always gave. The chain runs its checks
 * in order, a refused call never runs its hook, the chain has a fixed size, and an answer
 * that Link cannot keep (every parked place full) is Busy. A reply of the test stands in
 * for Link's. Over a real session: server_rig_test.cpp.
 * @ingroup fw_app */
#include <gtest/gtest.h>

#include <array>

#include "tpp/firmware.hpp"

namespace {

using tpp::fw::CallCtx;
using tpp::fw::Life;
using tpp::fw::LifeAnswer;
using tpp::fw::MethodDesc;
using tpp::fw::Runner;
using tpp::fw::Server;
using tpp::link::Rpc;
using tpp::link::Status;

/// A reply as Link's Reply<Rep> looks to the server. It records what it was given;
/// without room it refuses, as Link does when every parked place is full.
struct TestReply {
  bool room = true;              ///< Link has room for the answer.
  mutable int oks = 0;           ///< How many times ok() was called.
  mutable int fails = 0;         ///< How many times fail() was called.
  mutable Rpc failed = Rpc::Ok;  ///< The Rpc of the last fail().

  /// Answers Ok. @return Ok, or WouldBlock without room
  Status ok(const int& /*rep*/) const {
    ++oks;
    return room ? Status::Ok : Status::WouldBlock;
  }
  /// Answers rpc. @param rpc the answer @return Ok, or WouldBlock without room
  Status fail(Rpc rpc) const {
    ++fails;
    failed = rpc;
    return room ? Status::Ok : Status::WouldBlock;
  }
};

/// The method that every call of these tests calls.
constexpr MethodDesc kMethod{.id = 35, .name = "fwtest.v1.Lamp.Switch"};

/// What the checks and the hook of a test did, in order.
struct Trace {
  std::array<int, 8> checks{};  ///< The ids of the checks that ran.
  std::size_t count = 0;        ///< How many ran.
  int hooks = 0;                ///< How many times the hook ran.
  /// Notes that check id ran. @param id the check
  void ran(int id) {
    checks.at(count++) = id;
  }
};
Trace g_trace;  ///< The trace of the test that runs (gtest runs one test at a time).

/// Lets the call go on. @return Ok
Rpc First(const CallCtx& /*ctx*/) {
  g_trace.ran(1);
  return Rpc::Ok;
}
/// Lets the call go on. @return Ok
Rpc Second(const CallCtx& /*ctx*/) {
  g_trace.ran(2);
  return Rpc::Ok;
}
/// Refuses the call. @return FailedPrecondition
Rpc Refuse(const CallCtx& /*ctx*/) {
  g_trace.ran(9);
  return Rpc::FailedPrecondition;
}

/// One call of kMethod through server; the hook counts its runs and sets the reply.
/// @param server the server @param reply the reply @return what answer() returned
template <std::size_t N> Status Call(const Server<N>& server, const TestReply& reply) {
  int rep = 0;
  return server.answer(kMethod, reply, rep, [](int& r) {
    ++g_trace.hooks;
    r = 7;
    return Rpc::Ok;
  });
}

TEST(LifeCheck, GivesTheAnswerOfAppBaseInEveryLifeState) {
  struct Row {
    Life state;
    Rpc no_claim;     // the claim is off, or the device has an owner
    Rpc needs_owner;  // the claim is on and nobody owns the device
  };
  constexpr Row kRows[] = {
      {Life::Boot, Rpc::Unimplemented, Rpc::FailedPrecondition},
      {Life::Check, Rpc::Unimplemented, Rpc::FailedPrecondition},
      {Life::Unclaimed, Rpc::FailedPrecondition, Rpc::FailedPrecondition},
      {Life::LinkWait, Rpc::Unimplemented, Rpc::FailedPrecondition},
      {Life::Running, Rpc::Ok, Rpc::Ok},
      {Life::LinkLost, Rpc::Unimplemented, Rpc::FailedPrecondition},
      {Life::Safe, Rpc::Unimplemented, Rpc::FailedPrecondition},
  };
  for (const Row& row : kRows) {
    EXPECT_EQ(LifeAnswer(row.state, false), row.no_claim) << tpp::fw::LifeName(row.state);
    EXPECT_EQ(LifeAnswer(row.state, true), row.needs_owner)
        << tpp::fw::LifeName(row.state);
  }
}

TEST(Server, RunsTheChecksInTheirOrderThenTheHook) {
  Runner runner;
  Server<3> server({}, runner);
  ASSERT_TRUE(server.use(First).ok());
  ASSERT_TRUE(server.use(Second).ok());
  g_trace = {};
  const TestReply reply;
  EXPECT_TRUE(Call(server, reply).ok());
  ASSERT_EQ(g_trace.count, 2u);
  EXPECT_EQ(g_trace.checks[0], 1);
  EXPECT_EQ(g_trace.checks[1], 2);
  EXPECT_EQ(g_trace.hooks, 1);
  EXPECT_EQ(reply.oks, 1);
  EXPECT_EQ(reply.fails, 0);
}

TEST(Server, ARefusedCallNeverRunsItsHookNorTheChecksAfterTheRefusal) {
  Runner runner;
  Server<3> server({}, runner);
  ASSERT_TRUE(server.use(First).ok());
  ASSERT_TRUE(server.use(Refuse).ok());
  ASSERT_TRUE(server.use(Second).ok());
  g_trace = {};
  const TestReply reply;
  EXPECT_TRUE(Call(server, reply).ok());  // a refusal is an answer, and Link took it
  ASSERT_EQ(g_trace.count, 2u);           // Second never ran
  EXPECT_EQ(g_trace.checks[1], 9);
  EXPECT_EQ(g_trace.hooks, 0);
  EXPECT_EQ(reply.failed, Rpc::FailedPrecondition);
}

TEST(Server, LifeCheckRefusesEveryCallWhileTheRunnerIsNotRunning) {
  Runner runner;  // in Boot: nothing was started
  Server<1> server({}, runner);
  ASSERT_TRUE(server.use(tpp::fw::LifeCheck).ok());
  g_trace = {};
  const TestReply reply;
  EXPECT_TRUE(Call(server, reply).ok());
  EXPECT_EQ(g_trace.hooks, 0);
  EXPECT_EQ(reply.failed, Rpc::Unimplemented);
}

TEST(Server, TheChainHoldsMaxChecksAndNoNullCheck) {
  Runner runner;
  Server<2> server({}, runner);
  EXPECT_TRUE(server.use(nullptr) == Status::InvalidArgument);
  EXPECT_TRUE(server.use(First).ok());
  EXPECT_TRUE(server.use(Second).ok());
  EXPECT_TRUE(server.use(First) == Status::BufferTooSmall);
  EXPECT_EQ(server.checks(), 2u);
}

TEST(Server, AnAnswerThatLinkCannotKeepIsBusy) {
  Runner runner;
  Server<2> server({}, runner);
  ASSERT_TRUE(server.use(First).ok());
  g_trace = {};
  const TestReply full{.room = false};
  EXPECT_TRUE(Call(server, full) ==
              Status::Busy);  // the hook ran; Link refused its reply
  EXPECT_EQ(g_trace.hooks, 1);
  ASSERT_TRUE(server.use(Refuse).ok());
  EXPECT_TRUE(Call(server, full) ==
              Status::Busy);  // a refusal that Link cannot keep is Busy too
  EXPECT_EQ(g_trace.hooks, 1);
}

}  // namespace
