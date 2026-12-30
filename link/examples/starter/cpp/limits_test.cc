// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/limits_test.cc What the two starter devices (C and
 * C++) do with a value outside the contract of the Thermometer (starter README, decided
 * 2026-12-28): ConfigureReporting below 100 ms or above 60 s, with no interval or a
 * negative one, and ReplayReadings outside 1 to 60 end with INVALID_ARGUMENT, no
 * response, no item, and change nothing; the limits themselves are accepted, and an
 * interval is answered as asked, to the nanosecond. Each case runs on a wire in memory
 * with a clock that the test moves, against both devices. @ingroup link_examples */
#include <gtest/gtest.h>

#include "replay_rig.hpp"

namespace {

using starter_test::CDevice;
using starter_test::CppDevice;
using starter_test::Scene;
using tpp::link::Rpc;
using tpp::link::Status;

constexpr std::int32_t kMs = 1000000;  ///< Nanoseconds of a millisecond.

/// What one ConfigureReporting was answered: false when the call did not end.
struct Answer {
  bool ended = false;
  Rpc status = Rpc::Unavailable;
  /// The interval of the response; zero when there was none.
  google_protobuf_Duration interval{};
};

/// Asks ConfigureReporting with the interval seconds and nanos (has: the request holds
/// one) on a fresh scene with a fresh device of type D.
template <class D> Answer Ask(bool has, std::int64_t seconds, std::int32_t nanos) {
  D d;
  Scene s(d);
  Answer a;
  if (!s.Open() || s.Configure(starter::ConfigureReportingRequest{
                       .has_interval = has,
                       .interval = {.seconds = seconds, .nanos = nanos}}) != Status::Ok) {
    return a;
  }
  a.ended = s.Until([&] { return s.configured() + s.refused() == 1; }, 500);
  a.status = s.last_status();
  a.interval = s.last_response().interval;
  return a;
}

/// The interval is accepted and answered as asked, to the nanosecond.
template <class D> void Accepted(std::int64_t seconds, std::int32_t nanos) {
  const Answer a = Ask<D>(true, seconds, nanos);
  EXPECT_TRUE(a.ended) << seconds << " s " << nanos << " ns";
  EXPECT_EQ(a.status, Rpc::Ok) << seconds << " s " << nanos << " ns";
  EXPECT_EQ(a.interval.seconds, seconds);
  EXPECT_EQ(a.interval.nanos, nanos);
}

/// The call ends with INVALID_ARGUMENT and no response.
template <class D> void Refused(bool has, std::int64_t seconds, std::int32_t nanos) {
  const Answer a = Ask<D>(has, seconds, nanos);
  EXPECT_TRUE(a.ended) << seconds << " s " << nanos << " ns";
  EXPECT_EQ(a.status, Rpc::InvalidArgument)
      << has << ": " << seconds << " s " << nanos << " ns";
  EXPECT_EQ(a.interval.seconds, 0);
  EXPECT_EQ(a.interval.nanos, 0);
}

/// Just below, at and just above each limit, and the values that are no interval at all.
template <class D> void IntervalLimits() {
  Refused<D>(true, 0, 99 * kMs);       // 99 ms
  Refused<D>(true, 0, 100 * kMs - 1);  // one nanosecond below the lower limit
  Accepted<D>(0, 100 * kMs);           // the lower limit
  Accepted<D>(0, 100 * kMs + 1);       // one nanosecond above it
  Accepted<D>(1, 0);
  Accepted<D>(59, 999 * kMs + 999999);  // one nanosecond below the upper limit
  Accepted<D>(60, 0);                   // the upper limit
  Refused<D>(true, 60, 1);              // one nanosecond above it
  Refused<D>(true, 60, kMs);            // 60 s and 1 ms
  Refused<D>(true, 61, 0);
  Refused<D>(false, 0, 0);          // no interval
  Refused<D>(true, 0, 0);           // an interval of zero
  Refused<D>(true, -1, 0);          // -1 s
  Refused<D>(true, 0, -1);          // -1 ns
  Refused<D>(true, 1, 1000000000);  // nanos of one second
}

/// A refusal changes nothing: the interval in use stays, here 1 s (a refused 50 ms, 99 ms
/// or 61 s would show in the readings taken: 50 or 10 for 5 s, or none).
template <class D> void RefusalChangesNothing() {
  D d;
  Scene s(d);
  ASSERT_TRUE(s.Open());
  ASSERT_EQ(s.Configure(1000), Status::Ok);
  ASSERT_TRUE(s.Until([&] { return s.configured() == 1; }, 500));
  int refused = 0;
  for (const std::uint64_t ms : {50u, 99u, 61000u}) {
    ASSERT_EQ(s.Configure(ms), Status::Ok);
    ASSERT_TRUE(s.Until([&] { return s.refused() == refused + 1; }, 500));
    ++refused;
    EXPECT_EQ(s.last_status(), Rpc::InvalidArgument);
    const std::uint32_t before = d.Readings();
    s.Turn(5000);
    EXPECT_GE(d.Readings() - before, 4U)
        << ms << " ms asked: the interval in use must still be 1 s";
    EXPECT_LE(d.Readings() - before, 6U)
        << ms << " ms asked: the interval in use must still be 1 s";
  }
}

/// A replay of count readings ends with status and items, on a device that has taken more
/// than 60 readings.
template <class D> void Replay(std::int32_t count, Rpc status, int items) {
  D d;
  Scene s(d);
  ASSERT_TRUE(s.Open());
  ASSERT_EQ(s.Configure(100), Status::Ok);
  ASSERT_TRUE(s.Until([&] { return d.Readings() >= 62; }, 8000))
      << "the device took " << d.Readings() << " readings";
  ASSERT_EQ(s.Replay(count), Status::Ok);
  ASSERT_TRUE(s.Until([&] { return s.replay_done(); }, 3000)) << "count " << count;
  EXPECT_EQ(s.replay_status(), status) << "count " << count;
  EXPECT_EQ(s.items(), items) << "count " << count;
}

/// Just below, at and just above each limit of the count.
template <class D> void ReplayLimits() {
  // Neither -1 nor 1000 is asked: the request of the host is sized for the bounds of the
  // proto (2 bytes), so its encoder refuses a count that takes more (the Go host sends
  // -1: bounds step 11).
  Replay<D>(0, Rpc::InvalidArgument, 0);
  Replay<D>(1, Rpc::Ok, 1);  // the lower limit
  Replay<D>(2, Rpc::Ok, 2);
  Replay<D>(59, Rpc::Ok, 59);
  Replay<D>(60, Rpc::Ok, 60);  // the upper limit
  Replay<D>(61, Rpc::InvalidArgument, 0);
}

using CppD = CppDevice<starter::kLimits>;
TEST(StarterLimits, CIntervalLimits) {
  IntervalLimits<CDevice>();
}
TEST(StarterLimits, CppIntervalLimits) {
  IntervalLimits<CppD>();
}
TEST(StarterLimits, CRefusalChangesNothing) {
  RefusalChangesNothing<CDevice>();
}
TEST(StarterLimits, CppRefusalChangesNothing) {
  RefusalChangesNothing<CppD>();
}
TEST(StarterLimits, CReplayLimits) {
  ReplayLimits<CDevice>();
}
TEST(StarterLimits, CppReplayLimits) {
  ReplayLimits<CppD>();
}

}  // namespace
