// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/call/reason_test.cc The four statuses that only a callee answers,
 * with their google.rpc.Code numbers, and the short reason of a failure: Reply::fail with
 * a reason reaches the caller's Outcome::reason; one longer than kMaxReason and a failure
 * with Ok are refused, and a failure without one has none. Two links over the pair of
 * rig.hpp. @ingroup link_tests */
#include <string_view>

#include "link/tests/cpp/rig/stream_rig.hpp"

namespace tpp_test {
namespace {

constexpr Method<Interval, Interval> kUnary{.id = 35, .channel = 1};

static_assert(TPP_LINK_STATUS_NOT_FOUND == 5 && TPP_LINK_STATUS_PERMISSION_DENIED == 7 &&
              TPP_LINK_STATUS_OUT_OF_RANGE == 11 &&
              TPP_LINK_STATUS_UNAUTHENTICATED == 16);
static_assert(static_cast<int>(Rpc::NotFound) == 5 &&
              static_cast<int>(Rpc::PermissionDenied) == 7 &&
              static_cast<int>(Rpc::OutOfRange) == 11 &&
              static_cast<int>(Rpc::Unauthenticated) == 16);

/// Serves kUnary with fail(status, reason) (or fail(status) when reason is null), calls
/// it, and gives the outcome; answered is what fail returned.
Outcome<Interval> FailWith(Rpc status, const char* reason, Status& answered) {
  Pair<> p;
  Outcome<Interval> out;
  bool done = false;
  EXPECT_TRUE(p.Open());
  EXPECT_TRUE(p.a.serve(kUnary, [&](const Interval&, Reply<Interval> r) -> Status {
    answered = reason == nullptr ? r.fail(status) : r.fail(status, reason);
    if (!answered.ok()) {
      (void)r.fail(Rpc::Internal);  // the call still ends
    }
    return Status::Ok;
  }));
  const Result<Call> c = p.b.call(
      kUnary, Interval{1}, 5000,
      [&](const Outcome<Interval>& o) { out = o, done = true; }, p.now);
  EXPECT_TRUE(c);
  EXPECT_TRUE(RunUntil(p, [&] { return done; }));
  return out;
}

TEST(Reason, EachNewStatusReachesTheCallerWithItsReason) {
  TPP_SKIP_WITHOUT_CALLS();
  for (const Rpc s :
       {Rpc::NotFound, Rpc::PermissionDenied, Rpc::OutOfRange, Rpc::Unauthenticated}) {
    Status answered = Status::BadState;
    const Outcome<Interval> out = FailWith(s, "no grant for fade", answered);
    EXPECT_ST(answered, Ok);
    EXPECT_TRUE(out.status == s);
    EXPECT_EQ(out.reason(), std::string_view("no grant for fade"));
  }
}

TEST(Reason, TheLongestReasonIsTakenAndALongerOneIsRefused) {
  TPP_SKIP_WITHOUT_CALLS();
  const std::string longest(kMaxReason, 'r');
  Status answered = Status::BadState;
  Outcome<Interval> out = FailWith(Rpc::OutOfRange, longest.c_str(), answered);
  EXPECT_ST(answered, Ok);
  EXPECT_EQ(out.reason(), std::string_view(longest));
  const std::string longer(kMaxReason + 1, 'r');
  out = FailWith(Rpc::OutOfRange, longer.c_str(), answered);
  EXPECT_ST(answered, InvalidArgument);  // refused, nothing sent: the handler then fails
                                         // with Internal and no reason
  EXPECT_TRUE(out.status == Rpc::Internal);
  EXPECT_TRUE(out.reason().empty());
}

TEST(Reason, AFailureWithOkIsRefusedAndOneWithoutAReasonHasNone) {
  TPP_SKIP_WITHOUT_CALLS();
  Status answered = Status::BadState;
  Outcome<Interval> out = FailWith(Rpc::Ok, "fine", answered);
  EXPECT_ST(answered, InvalidArgument);
  out = FailWith(Rpc::NotFound, nullptr, answered);
  EXPECT_ST(answered, Ok);
  EXPECT_TRUE(out.status == Rpc::NotFound);
  EXPECT_TRUE(out.reason().empty());
}

}  // namespace
}  // namespace tpp_test
