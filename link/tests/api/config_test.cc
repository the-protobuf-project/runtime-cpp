// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/config_test.cc tpp_link_state_size and tpp_link_wire_unit_size:
 * the sizes of spec.md section 13. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/state_size.h"

namespace {

using tpp_test::Config;

// Bytes of slot buffers: both channel 0 buffers of 64, the rx and tx pools.
constexpr std::uint32_t Buffers(std::uint32_t rx, std::uint32_t tx,
                                std::uint32_t max_message) {
  return 128U + (rx + tx) * max_message;
}

TEST(StateSize, DefaultsFollowTheSpecFormula) {
  const tpp_link_config cfg = Config();
  EXPECT_EQ(tpp_link_state_size(&cfg),
            TPP_LINK_STATE_BYTES(4, 2, 2, 4) + Buffers(2, 2, 1024));
  // spec.md section 13: the buffers of the defaults are 4224 bytes (4736 - 512).
  EXPECT_EQ(Buffers(2, 2, 1024), 4224U);
}

TEST(StateSize, SmallDeviceFollowsTheSpecFormula) {
  tpp_link_config cfg = Config();
  cfg.channels = 2;
  cfg.rx_slots = 1;
  cfg.tx_slots = 1;
  cfg.max_calls = 2;
  cfg.max_message = 256;
  EXPECT_EQ(tpp_link_state_size(&cfg), TPP_LINK_STATE_BYTES(2, 1, 1, 2) + 640U);
}

TEST(StateSize, ZeroFieldsMeanTheDefaults) {
  tpp_link_config explicit_cfg = Config();
  explicit_cfg.channels = 4;
  explicit_cfg.max_message = 1024;
  explicit_cfg.rx_slots = 2;
  explicit_cfg.tx_slots = 2;
  explicit_cfg.max_calls = 4;
  explicit_cfg.frag_window = 8;
  explicit_cfg.setup_timeout_ms = 10000;
  const tpp_link_config zero_cfg = Config();
  EXPECT_EQ(tpp_link_state_size(&explicit_cfg), tpp_link_state_size(&zero_cfg));
  EXPECT_NE(tpp_link_state_size(&explicit_cfg), 0U);
}

TEST(StateSize, GrowsWithEveryDimension) {
  const tpp_link_config base = Config();
  const std::uint32_t n = tpp_link_state_size(&base);
  tpp_link_config c = base;
  c.channels = 5;
  EXPECT_GT(tpp_link_state_size(&c), n);
  c = base;
  c.max_message = 2048;
  EXPECT_EQ(tpp_link_state_size(&c), n + 4U * 1024U);
  c = base;
  c.rx_slots = 3;
  EXPECT_EQ(tpp_link_state_size(&c),
            n + 1024U + static_cast<std::uint32_t>(sizeof(tpp_link_rx_slot)));
  c = base;
  c.max_calls = 5;
  EXPECT_EQ(tpp_link_state_size(&c),
            n + static_cast<std::uint32_t>(sizeof(tpp_link_call_out) +
                                           sizeof(tpp_link_call_in)));
}

TEST(StateSize, AStreamBindingAddsItsFrameBuffer) {
  TPP_SKIP_WITHOUT_STREAM();
  const tpp_link_config dgram_cfg = Config();
  const std::uint32_t datagram = tpp_link_state_size(&dgram_cfg);
  tpp_link_config stream =
      Config(TPP_LINK_T_ORDERED | TPP_LINK_T_INTEGRITY);  // no boundaries: COBS, no CRC
  EXPECT_EQ(tpp_link_state_size(&stream), datagram + 245U);  // Fmax of 244 bytes
  stream = Config(0);  // no boundaries, no integrity: COBS and CRC
  EXPECT_EQ(tpp_link_state_size(&stream),
            datagram + 249U);  // spec.md section 4.4: 248 + 1
}

TEST(WireUnitSize, DatagramIsTheMtu) {
  tpp_link_config cfg = Config();
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 20U);
  cfg.mtu = 244;
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 244U);
  cfg = Config(TPP_LINK_T_BOUNDARIES);  // CRC trailer on a datagram: the unit holds it
  cfg.mtu = 24;
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 24U);
}

TEST(WireUnitSize, StreamIsLeadingZeroFrameAndDelimiter) {
  TPP_SKIP_WITHOUT_STREAM();
  tpp_link_config cfg = Config(TPP_LINK_T_ORDERED | TPP_LINK_T_INTEGRITY);
  cfg.mtu = 244;
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 1U + 245U + 1U);
  cfg = Config(0);  // with CRC: n = 248, Fmax = 249
  cfg.mtu = 244;
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 251U);
  cfg.mtu = 20;
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 1U + 25U + 1U);
  cfg.mtu = 1000;  // n = 1004: four code bytes of 254
  EXPECT_EQ(tpp_link_wire_unit_size(&cfg), 1U + 1008U + 1U);
}

}  // namespace
