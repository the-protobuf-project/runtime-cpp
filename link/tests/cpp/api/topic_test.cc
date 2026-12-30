// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/topic_test.cc Typed topics: a publish (best effort and
 * acknowledged) arrives through a codec; what the publisher learns when the peer cannot
 * take it. @ingroup link_tests */
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Topic<Reading> kBest{.id = 32, .channel = 1};
constexpr Topic<Reading> kAcked{.id = 33, .channel = 2, .acknowledged = true};
constexpr Topic<Blob> kBlob{.id = 34, .channel = 1, .acknowledged = true};

/// What the receiving side saw, and what the sending side was told.
struct Seen {
  std::vector<Reading> readings;  ///< Every Reading handed to a handler.
  int blobs = 0;                  ///< Blobs handed to a handler.
  std::uint32_t blob_bytes = 0;   ///< Bytes of the last Blob.
  int calls = 0;                  ///< Handler calls.
  /// Refuse this many times with Busy before taking a message.
  int busy_first = 0;
  std::vector<Rpc> results;  ///< Final statuses of acknowledged publishes.
};

TEST(Topic, BestEffortArrivesThroughTheCodec) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.on(kBest, [&s](const Reading& r) { s.readings.push_back(r); }), Ok);
  EXPECT_ST(p.b.publish(kBest, Reading{.centi_c = -1250, .uptime_s = 70000}, p.now), Ok);
  p.Settle();
  ASSERT_EQ(s.readings.size(), 1U);
  EXPECT_EQ(s.readings[0].centi_c, -1250);
  EXPECT_EQ(s.readings[0].uptime_s, 70000U);
}

TEST(Topic, AcknowledgedReportsTheFinalStatus) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on(kAcked, [&s](const Reading& r) -> Status {
    s.readings.push_back(r);
    return Status::Ok;
  });
  EXPECT_ST(p.b.publish(kAcked, Reading{.centi_c = 2150, .uptime_s = 1}, p.now,
                        [&s](Rpc r) { s.results.push_back(r); }),
            Ok);
  EXPECT_TRUE(s.results.empty());  // not before the peer's ACK
  p.Settle();
  ASSERT_EQ(s.readings.size(), 1U);
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Ok);
}

TEST(Topic, AMessageLargerThanTheUnitIsFragmentedAndWhole) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  p.a.on(kBlob, [&s](const Blob& b) {
    ++s.blobs;
    s.blob_bytes = b.n;
  });
  Blob b;
  b.n = 200;
  for (std::uint32_t i = 0; i < b.n; ++i) {
    b.data[i] = static_cast<std::uint8_t>(i);
  }
  EXPECT_ST(p.b.publish(kBlob, b, p.now, [&s](Rpc r) { s.results.push_back(r); }), Ok);
  p.Settle();
  EXPECT_EQ(s.blobs, 1);
  EXPECT_EQ(s.blob_bytes, 200U);
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Ok);
}

TEST(Topic, NoHandlerIsUnimplementedForThePublisher) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(
      p.b.publish(kAcked, Reading{}, p.now, [&s](Rpc r) { s.results.push_back(r); }), Ok);
  p.Settle();
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Unimplemented);
}

TEST(Topic, ABusyHandlerIsAskedAgain) {
  Pair<> p;
  Seen s;
  s.busy_first = 2;
  ASSERT_TRUE(p.Open());
  p.a.on(kAcked, [&s](const Reading& r) -> Status {
    ++s.calls;
    if (s.calls <= s.busy_first) {
      return Status::Busy;
    }
    s.readings.push_back(r);
    return Status::Ok;
  });
  p.b.publish(kAcked, Reading{.centi_c = 5, .uptime_s = 6}, p.now,
              [&s](Rpc r) { s.results.push_back(r); });
  p.Run(1000);
  EXPECT_EQ(s.calls, 3);
  ASSERT_EQ(s.readings.size(), 1U);
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Ok);
}

TEST(Topic, APayloadThatDoesNotDecodeIsInvalidArgument) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  constexpr Topic<Blob> sent_as_blob{.id = 33, .channel = 2, .acknowledged = true};
  p.a.on(kAcked, [&s](const Reading&) {
    ++s.calls;
  });  // expects a Reading, gets 3 bytes of nothing useful
  Blob b;
  b.n = 3;
  p.b.publish(sent_as_blob, b, p.now, [&s](Rpc r) { s.results.push_back(r); });
  p.Settle();
  EXPECT_EQ(s.calls, 0);
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::InvalidArgument);
}

TEST(Topic, AHandlerForAMethodIdIsUnsupported) {
  Pair<> p;
  Seen s;
  ASSERT_TRUE(p.Open());
  constexpr Method<Interval, Interval> m{.id = 33, .channel = 2};
  p.a.serve(m, [](const Interval&, Reply<Interval>) -> Status { return Status::Ok; });
  p.b.publish(kAcked, Reading{}, p.now, [&s](Rpc r) { s.results.push_back(r); });
  p.Settle();
  ASSERT_EQ(s.results.size(), 1U);
  EXPECT_TRUE(s.results[0] == Rpc::Unimplemented);
}

TEST(Topic, AStreamBindingCarriesTheSameMessages) {
  TPP_SKIP_WITHOUT_STREAM();
  constexpr Limits stream{.max_packet = 244,
                          .mtu = 20,
                          .channels = 4,
                          .max_message = 256,
                          .rx_slots = 1,
                          .tx_slots = 1,
                          .max_calls = 2,
                          .handlers = 2,
                          .stream = true};
  Pair<stream> p;
  Seen s;
  ASSERT_TRUE(p.a.ok() && p.b.ok());
  ASSERT_TRUE(p.Open());
  p.a.on(kBest, [&s](const Reading& r) { s.readings.push_back(r); });
  EXPECT_ST(p.b.publish(kBest, Reading{.centi_c = 7, .uptime_s = 8}, p.now), Ok);
  p.Settle();
  ASSERT_EQ(s.readings.size(), 1U);
  EXPECT_EQ(s.readings[0].centi_c, 7);
}

}  // namespace
}  // namespace tpp_test
