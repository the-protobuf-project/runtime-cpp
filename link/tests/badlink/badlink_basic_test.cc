// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/badlink_basic_test.cc The bad link on the send side:
 * identity, drop, corruption, backpressure, errors, bounds. @ingroup link_tests */
#include <cstdint>

#include "link/tests/badlink/bad_support.h"

namespace {

using host_test::Bad;
using host_test::Bytes;
using host_test::MakeUnit;
using host_test::Sink;

constexpr tpp_host_bad_rates kNone = {0, 0, 0, 0, 0};

TEST(BadLinkSend, AllRatesZeroIsTheIdentity) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 5, kNone);
  b.Init();
  for (std::uint32_t i = 0; i < 1000; i++) {
    ASSERT_EQ(b.Send(MakeUnit(i, 4 + i % 61)), TPP_LINK_OK);
  }
  ASSERT_EQ(sink.got.size(), 1000U);
  for (std::uint32_t i = 0; i < 1000; i++) {
    ASSERT_EQ(sink.got[i], MakeUnit(i, 4 + i % 61));
  }
  const tpp_host_bad_counters c = b.Stats();
  EXPECT_EQ(c.in, 1000U);
  EXPECT_EQ(c.out, 1000U);
  EXPECT_EQ(c.dropped + c.repeated + c.reordered + c.delayed + c.corrupted + c.refused,
            0U);
  EXPECT_EQ(tpp_host_bad_stored(&b.bad), 0U);
  EXPECT_EQ(tpp_host_bad_next_deadline(&b.bad), UINT64_MAX);
}

TEST(BadLinkSend, TheOtherDirectionAndTheFactsPassThrough) {
  Sink sink;
  Bad b(sink.Ops(0x5), TPP_HOST_BAD_SEND, 5, {1000, 0, 0, 0, 0});
  b.Init();
  EXPECT_EQ(b.ops.mtu, 64U);
  EXPECT_EQ(b.ops.flags, 0x5U);
  std::uint8_t buf[8];
  std::uint32_t len = 7;
  EXPECT_EQ(b.ops.receive(b.ops.user, buf, sizeof buf, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
}

TEST(BadLinkSend, DropAllDeliversNothing) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 9, {1000, 0, 0, 0, 0});
  b.Init();
  for (std::uint32_t i = 0; i < 500; i++) {
    ASSERT_EQ(b.Send(MakeUnit(i, 20)), TPP_LINK_OK);
  }
  EXPECT_TRUE(sink.got.empty());
  const tpp_host_bad_counters c = b.Stats();
  EXPECT_EQ(c.in, 500U);
  EXPECT_EQ(c.dropped, 500U);
  EXPECT_EQ(c.out, 0U);
}

TEST(BadLinkSend, CorruptionChangesBytesNeverTheLength) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 77, {0, 0, 0, 0, 1000});
  b.Init();
  for (std::uint32_t i = 0; i < 2000; i++) {
    ASSERT_EQ(b.Send(MakeUnit(i, 1 + i % 64)), TPP_LINK_OK);
  }
  ASSERT_EQ(sink.got.size(), 2000U);
  for (std::uint32_t i = 0; i < 2000; i++) {
    Bytes want = MakeUnit(i, 1 + i % 64);
    ASSERT_EQ(sink.got[i].size(), want.size());
    std::size_t diff = 0;
    for (std::size_t k = 0; k < want.size(); k++) {
      diff += sink.got[i][k] != want[k] ? 1U : 0U;
    }
    ASSERT_EQ(diff, 1U) << "unit " << i;
  }
  EXPECT_EQ(b.Stats().corrupted, 2000U);
}

TEST(BadLinkSend, FullStoreSaysWouldBlockUntilUnitsAreDue) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 3, {0, 0, 0, 1000, 0}, 4, 64);
  b.cfg.delay_min_ms = 100;
  b.cfg.delay_max_ms = 100;
  b.Init();
  for (std::uint32_t i = 0; i < 4; i++) {
    ASSERT_EQ(b.Send(MakeUnit(i, 10)), TPP_LINK_OK);
  }
  EXPECT_EQ(b.Send(MakeUnit(4, 10)), TPP_LINK_E_WOULD_BLOCK);
  EXPECT_EQ(b.Stats().refused, 1U);
  EXPECT_EQ(tpp_host_bad_stored(&b.bad), 4U);
  EXPECT_EQ(tpp_host_bad_next_deadline(&b.bad), 100U);
  EXPECT_EQ(tpp_host_bad_advance(&b.bad, 99), TPP_LINK_OK);
  EXPECT_TRUE(sink.got.empty());
  EXPECT_EQ(tpp_host_bad_advance(&b.bad, 100), TPP_LINK_OK);
  ASSERT_EQ(sink.got.size(), 4U);
  for (std::uint32_t i = 0; i < 4; i++) {
    EXPECT_EQ(sink.got[i], MakeUnit(i, 10));
  }
  EXPECT_EQ(b.Send(MakeUnit(5, 10)), TPP_LINK_OK);
}

TEST(BadLinkSend, ARefusedUnitIsKeptAndGoesFirst) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 3, kNone);
  b.Init();
  sink.block = true;
  for (std::uint32_t i = 0; i < 3; i++) {
    ASSERT_EQ(b.Send(MakeUnit(i, 10)), TPP_LINK_OK);
  }
  EXPECT_TRUE(sink.got.empty());
  EXPECT_EQ(tpp_host_bad_stored(&b.bad), 3U);
  sink.block = false;
  ASSERT_EQ(b.Send(MakeUnit(3, 10)), TPP_LINK_OK);
  ASSERT_EQ(sink.got.size(), 4U);
  for (std::uint32_t i = 0; i < 4; i++) {
    EXPECT_EQ(sink.got[i], MakeUnit(i, 10));
  }
}

TEST(BadLinkSend, AHardInnerErrorDropsTheUnitAndIsReported) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 3, kNone);
  b.Init();
  sink.fail = TPP_LINK_E_BAD_STATE;
  ASSERT_EQ(b.Send(MakeUnit(0, 10)), TPP_LINK_OK);
  EXPECT_EQ(b.Stats().send_errors, 1U);
  EXPECT_EQ(tpp_host_bad_stored(&b.bad), 0U);
  sink.fail = 0;
  EXPECT_EQ(tpp_host_bad_advance(&b.bad, 1), TPP_LINK_OK);
}

TEST(BadLinkSend, BoundsAndConfiguration) {
  Sink sink;
  Bad b(sink.Ops(), TPP_HOST_BAD_SEND, 3, kNone, 4, 32);
  b.Init();
  EXPECT_EQ(b.Send(MakeUnit(0, 33)), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(b.ops.send(b.ops.user, nullptr, 4), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(b.ops.send(b.ops.user, MakeUnit(0, 4).data(), 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  tpp_host_bad t = {};
  tpp_host_bad_config c = b.cfg;
  c.rates.drop = 1001;
  EXPECT_EQ(tpp_host_bad_init(&t, &c), TPP_LINK_E_INVALID_ARGUMENT);
  c = b.cfg;
  c.data_len = 4 * 32 - 1;
  EXPECT_EQ(tpp_host_bad_init(&t, &c), TPP_LINK_E_BUFFER_TOO_SMALL);
  c = b.cfg;
  c.slot_count = 0;
  EXPECT_EQ(tpp_host_bad_init(&t, &c), TPP_LINK_E_INVALID_ARGUMENT);
  c = b.cfg;
  c.direction = 2;
  EXPECT_EQ(tpp_host_bad_init(&t, &c), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_host_bad_init(nullptr, &c), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
