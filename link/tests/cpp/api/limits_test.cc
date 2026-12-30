// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/limits_test.cc Limits and refusals: a full handler table, a
 * retired id, a payload that is too large, ids and channels out of range.
 * @ingroup link_tests */
#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Topic<Reading> kT32{.id = 32, .channel = 1};
constexpr Topic<Reading> kT33{.id = 33, .channel = 1, .acknowledged = true};
constexpr Topic<Reading> kT34{.id = 34, .channel = 2, .acknowledged = true};
constexpr Topic<Reading> kT35{.id = 35, .channel = 2};
constexpr Topic<Blob> kBlob{.id = 35, .channel = 1};

/// A handler that counts its calls.
struct Count {
  int* n;  ///< The counter.
  /// Counts one.
  void operator()(const Reading&) const {
    ++*n;
  }
};

TEST(Limits, TheHandlerTableIsFullAndSaysSo) {
  Pair<> p;  // four entries
  int n = 0;
  EXPECT_ST(p.a.on(kT32, Count{&n}), Ok);
  EXPECT_ST(p.a.on(kT33, Count{&n}), Ok);
  EXPECT_ST(p.a.on(kT34, Count{&n}), Ok);
  EXPECT_ST(p.a.on(kT35, Count{&n}), Ok);
  constexpr Topic<Reading> fifth{.id = 36, .channel = 1};
  EXPECT_ST(p.a.on(fifth, Count{&n}), BufferTooSmall);
  EXPECT_ST(p.a.serve(Method<Reading, Reading>{.id = 37, .channel = 1},
                      [](const Reading&, Reply<Reading>) { return Status::Ok; }),
            BufferTooSmall);
  EXPECT_ST(p.a.retire(36), BufferTooSmall);
  EXPECT_ST(p.a.on(kT33, Count{&n}),
            Ok);  // an id that has its entry is rebound, not added
  EXPECT_ST(p.a.on(Topic<Reading>{.id = 5, .channel = 1}, Count{&n}),
            InvalidArgument);  // below the first id
}

TEST(Limits, ARetiredIdIsRefusedBothWays) {
  Pair<> p;
  int n = 0;
  std::vector<Rpc> got;
  ASSERT_TRUE(p.Open());
  ASSERT_TRUE(p.a.on(kT34, Count{&n}));
  EXPECT_ST(p.a.retire(34), Ok);  // the handler's entry becomes the mark: no extra entry
  EXPECT_ST(p.a.retire(34), Ok);
  EXPECT_ST(p.a.publish(kT34, Reading{}, p.now), UnknownId);  // a send of it
  EXPECT_ST(p.a.on(kT34, Count{&n}), UnknownId);              // and no new handler for it
  EXPECT_ST(p.b.publish(kT34, Reading{}, p.now, [&got](Rpc r) { got.push_back(r); }),
            Ok);  // an arriving one
  p.Settle();
  EXPECT_EQ(n, 0);
  ASSERT_EQ(got.size(), 1U);
  EXPECT_TRUE(got[0] == Rpc::Unimplemented);  // the peer is told UNKNOWN_ID
  const Result<Call> c = p.a.call(
      Method<Reading, Reading>{.id = 34, .channel = 2}, Reading{}, 100,
      [](const Outcome<Reading>&) {}, p.now);
  EXPECT_ST(c.status(), UnknownId);
}

TEST(Limits, ARetiredIdWithoutAHandlerTakesAnEntry) {
  Pair<> p;
  EXPECT_ST(p.a.retire(35), Ok);
  EXPECT_ST(p.a.publish(kT35, Reading{}, 0), UnknownId);
  EXPECT_ST(p.a.retire(3), InvalidArgument);
}

TEST(Limits, APayloadAboveMaxMessageIsTooLarge) {
  Pair<> p;
  ASSERT_TRUE(p.Open());
  Blob b;
  b.n = 257;  // max_message is 256
  EXPECT_ST(p.a.publish(kBlob, b, p.now), TooLarge);
  b.n = 256;
  EXPECT_ST(p.a.publish(kBlob, b, p.now), Ok);
  EXPECT_EQ(p.pa.refused, 0);
}

TEST(Limits, APayloadAboveThePeersMaxMessageIsTooLarge) {
  constexpr Limits small{.max_packet = 244,
                         .mtu = 20,
                         .channels = 4,
                         .max_message = 64,
                         .rx_slots = 1,
                         .tx_slots = 1,
                         .max_calls = 2,
                         .handlers = 2};
  Pair<kLimits, small> p;
  ASSERT_TRUE(p.Open());
  Blob b;
  b.n = 100;
  EXPECT_ST(p.a.publish(kBlob, b, p.now), TooLarge);  // fits here, not there
  EXPECT_ST(p.b.publish(kBlob, b, p.now), TooLarge);  // does not even fit here
  b.n = 64;
  EXPECT_ST(p.a.publish(kBlob, b, p.now), Ok);
}

TEST(Limits, TheEncodeBufferIsLimitedBySizeToo) {
  constexpr Limits tiny{.max_packet = 244,
                        .mtu = 20,
                        .channels = 4,
                        .max_message = 256,
                        .rx_slots = 1,
                        .tx_slots = 1,
                        .max_calls = 2,
                        .handlers = 2,
                        .scratch = 16};
  Pair<tiny> p;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.publish(kT32, Reading{.centi_c = 1, .uptime_s = 2}, p.now),
            Ok);  // 12 bytes fit
  Blob b;
  b.n = 17;
  EXPECT_ST(p.a.publish(kBlob, b, p.now), TooLarge);
}

TEST(Limits, ABadChannelOrAnIdAboveTheAgreedNamesIsRefused) {
  Pair<> p;
  ASSERT_TRUE(p.Open());
  EXPECT_ST(p.a.publish(Topic<Reading>{.id = 32, .channel = 0}, Reading{}, p.now),
            InvalidArgument);
  EXPECT_ST(p.a.publish(Topic<Reading>{.id = 32, .channel = 4}, Reading{}, p.now),
            InvalidArgument);
  EXPECT_ST(p.a.publish(Topic<Reading>{.id = 36, .channel = 1}, Reading{}, p.now),
            UnknownId);  // four names: 32..35
}

TEST(Limits, PublishBeforeOpenIsNotOpen) {
  Pair<> p;
  EXPECT_ST(p.a.publish(kT32, Reading{}, p.now), NotOpen);
}

}  // namespace
}  // namespace tpp_test
