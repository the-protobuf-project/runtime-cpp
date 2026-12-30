// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/badlink_rates_test.cc The bad link on the send side in
 * virtual time: same seed same trace, rates over 100,000 units, no unit invented.
 * @ingroup link_tests */
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

#include "link/tests/badlink/bad_support.h"

namespace {

using host_test::Bad;
using host_test::Bytes;
using host_test::MakeUnit;
using host_test::Sink;
using host_test::UnitId;

// The unit sent at time i: id i, length 4 + i % 40.
Bytes Sent(std::uint32_t i) {
  return MakeUnit(i, 4 + i % 40);
}

/// What the sink got through the bad link: the units, the time each came, and the
/// counters at the end.
struct Trace {
  std::vector<Bytes> got;
  std::vector<std::uint64_t> at;
  tpp_host_bad_counters c = {};
};

// Send n units, one per virtual millisecond, then let time run on until nothing is
// stored.
Trace Drive(std::uint64_t seed, tpp_host_bad_rates rates, std::uint32_t n,
            std::uint32_t dmin = 0, std::uint32_t dmax = 0, std::uint32_t hold = 0) {
  Sink sink;
  std::uint64_t clock = 0;
  sink.clock = &clock;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, seed, rates, 64, 64);
  b.cfg.delay_min_ms = dmin;
  b.cfg.delay_max_ms = dmax;
  b.cfg.reorder_hold_ms = hold;
  b.Init();
  for (std::uint32_t i = 0; i < n; i++) {
    clock = i;
    EXPECT_EQ(tpp_host_bad_advance(&b.bad, clock), TPP_LINK_OK);
    EXPECT_EQ(b.Send(Sent(i)), TPP_LINK_OK) << "unit " << i;
  }
  for (std::uint64_t t = n; tpp_host_bad_stored(&b.bad) != 0 && t < n + 100000ULL; t++) {
    clock = t;
    EXPECT_EQ(tpp_host_bad_advance(&b.bad, clock), TPP_LINK_OK);
  }
  EXPECT_EQ(tpp_host_bad_stored(&b.bad), 0U);
  return Trace{sink.got, sink.at, b.Stats()};
}

TEST(BadLinkTrace, SameSeedSameDeliveriesAnotherSeedOther) {
  const tpp_host_bad_rates mixed = {100, 100, 100, 100, 100};
  const Trace a = Drive(42, mixed, 3000, 1, 20, 5);
  const Trace b = Drive(42, mixed, 3000, 1, 20, 5);
  const Trace c = Drive(43, mixed, 3000, 1, 20, 5);
  EXPECT_EQ(a.got, b.got);
  EXPECT_EQ(a.at, b.at);
  EXPECT_EQ(a.c.dropped, b.c.dropped);
  EXPECT_EQ(a.c.corrupted, b.c.corrupted);
  EXPECT_NE(a.got, c.got);
  EXPECT_NE(a.at, c.at);
  EXPECT_GT(a.got.size(), 2000U);
}

// The count of a fate must be within five standard deviations of n * rate / 1000.
void ExpectWithin(std::uint64_t count, std::uint32_t n, std::uint32_t rate,
                  const char* what) {
  const double p = rate / 1000.0;
  const double mean = n * p;
  const double tol = 5.0 * std::sqrt(n * p * (1.0 - p)) + 1.0;
  EXPECT_NEAR(static_cast<double>(count), mean, tol)
      << what << " at " << rate << " per mille";
}

TEST(BadLinkTrace, RatesHoldOver100000Units) {
  const std::uint32_t n = 100000;
  for (std::uint32_t rate : {20U, 100U, 500U}) {
    const Trace d = Drive(7, {rate, 0, 0, 0, 0}, n);
    ExpectWithin(d.c.dropped, n, rate, "drop");
    EXPECT_EQ(d.got.size(), n - d.c.dropped);
  }
  const Trace r = Drive(8, {0, 100, 0, 0, 0}, n);
  ExpectWithin(r.c.repeated, n, 100, "repeat");
  EXPECT_EQ(r.c.repeat_skipped, 0U);
  EXPECT_EQ(r.got.size(), n + r.c.repeated);
  const Trace o = Drive(9, {0, 0, 100, 0, 0}, n, 0, 0, 3);
  ExpectWithin(o.c.reordered, n, 100, "reorder");
  EXPECT_EQ(o.got.size(), n);
  const Trace y = Drive(10, {0, 0, 0, 100, 0}, n, 2, 9);
  ExpectWithin(y.c.delayed, n, 100, "delay");
  EXPECT_EQ(y.got.size(), n);
  Trace k = Drive(11, {0, 0, 0, 0, 100}, n);
  ExpectWithin(k.c.corrupted, n, 100, "corrupt");
  std::uint64_t changed = 0;
  for (std::size_t i = 0; i < k.got.size(); i++) {
    changed += k.got[i] != Sent(static_cast<std::uint32_t>(i)) ? 1U : 0U;
  }
  EXPECT_EQ(changed, k.c.corrupted);  // each corruption is seen, and nothing else changed
}

TEST(BadLinkTrace, DelayAddsWithinTheRangeAndNothingElse) {
  Trace y = Drive(21, {0, 0, 0, 300, 0}, 5000, 5, 15);
  ASSERT_EQ(y.got.size(), 5000U);
  std::uint64_t late = 0;
  for (std::size_t i = 0; i < y.got.size(); i++) {
    std::uint32_t id = UnitId(y.got[i]);
    ASSERT_EQ(y.got[i], Sent(id));
    std::uint64_t waited = y.at[i] - id;
    ASSERT_TRUE(waited == 0 || (waited >= 5 && waited <= 15))
        << "unit " << id << " waited " << waited;
    late += waited != 0 ? 1U : 0U;
  }
  EXPECT_EQ(late, y.c.delayed);
}

TEST(BadLinkTrace, ReorderOnlyChangesTheOrder) {
  Trace plain = Drive(5, {0, 0, 0, 0, 0}, 2000);
  for (std::size_t i = 0; i < plain.got.size(); i++) {
    ASSERT_EQ(UnitId(plain.got[i]), i);
  }
  Trace o = Drive(5, {0, 0, 300, 0, 0}, 2000, 0, 0, 40);
  ASSERT_EQ(o.got.size(), 2000U);
  std::vector<int> seen(2000, 0);
  std::uint64_t inversions = 0;
  for (std::size_t i = 0; i < o.got.size(); i++) {
    std::uint32_t id = UnitId(o.got[i]);
    ASSERT_LT(id, 2000U);
    seen[id]++;
    ASSERT_EQ(o.got[i], Sent(id));
    inversions += i > 0 && UnitId(o.got[i - 1]) > id ? 1U : 0U;
  }
  for (const int s : seen) {
    ASSERT_EQ(s, 1);  // a permutation: none lost, none repeated
  }
  EXPECT_GT(inversions, 100U);
  EXPECT_GT(o.c.reordered, 400U);
}

TEST(BadLinkTrace, NoUnitIsInvented) {
  const std::uint32_t n = 4000;
  const Trace a = Drive(31, {150, 150, 150, 150, 0}, n, 1, 30, 10);
  std::map<std::uint32_t, int> copies;
  for (const Bytes& u : a.got) {
    std::uint32_t id = UnitId(u);
    ASSERT_LT(id, n);
    ASSERT_EQ(u, Sent(id));  // without corruption each delivery is a sent unit, whole
    copies[id]++;
  }
  for (const auto& kv : copies) {
    ASSERT_LE(kv.second, 2) << "unit " << kv.first;
  }
  EXPECT_EQ(
      a.got.size(),
      n - a.c.dropped + a.c.repeated);  // every delivered unit is a first or a repeat
  const Trace k = Drive(32, {100, 100, 100, 100, 300}, n, 1, 30, 10);
  std::map<std::size_t, std::vector<std::uint32_t>> by_len;  // sent units by length
  for (std::uint32_t i = 0; i < n; i++) {
    by_len[Sent(i).size()].push_back(i);
  }
  for (const Bytes& u : k.got) {
    ASSERT_GE(u.size(), 4U);
    ASSERT_LE(u.size(), 43U);
    bool near = false;
    for (std::uint32_t id : by_len[u.size()]) {
      Bytes s = Sent(id);
      std::size_t diff = 0;
      for (std::size_t j = 0; j < s.size(); j++) {
        diff += s[j] != u[j] ? 1U : 0U;
      }
      if (diff <= 1) {
        near = true;
        break;
      }
    }
    ASSERT_TRUE(near) << "a delivered unit matches no sent unit within one byte";
  }
  EXPECT_LE(k.got.size(), 2U * n);
}

}  // namespace
