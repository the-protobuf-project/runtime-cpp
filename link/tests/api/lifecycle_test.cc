// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/lifecycle_test.cc init, deinit, get_state, get_peer_info and
 * get_counters: what is implemented in this scaffold. @ingroup link_tests */
#include <cstdint>
#include <cstddef>
#include <cstring>

#include "gtest/gtest.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Block;
using tpp_test::Config;
using tpp_test::Link;

TEST(Init, TakesAlignedMemoryOfExactSize) {
  const tpp_link_config cfg = Config();
  Block block(tpp_link_state_size(&cfg));
  tpp_link* l = nullptr;
  EXPECT_EQ(tpp_link_init(block.data(), block.size(), &cfg, &l), TPP_LINK_OK);
  ASSERT_NE(l, nullptr);
  EXPECT_EQ(tpp_link_get_state(l), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_OK);
}

TEST(Init, TooSmallMemoryStaysTheCallers) {
  const tpp_link_config cfg = Config();
  const std::uint32_t need = tpp_link_state_size(&cfg);
  Block block(need);
  std::memset(block.data(), 0xAA, block.size());
  tpp_link* l =
      reinterpret_cast<tpp_link*>(block.data());  // must be reset to NULL by the failure
  EXPECT_EQ(tpp_link_init(block.data(), need - 1U, &cfg, &l),
            TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(l, nullptr);
  for (std::uint32_t i = 0; i < need; ++i) {
    ASSERT_EQ(block.bytes()[i], 0xAAU);
  }
}

TEST(Init, MisalignedOrNullMemoryIsRefused) {
  const tpp_link_config cfg = Config();
  Block block(tpp_link_state_size(&cfg) + 8U);
  tpp_link* l = nullptr;
  EXPECT_EQ(tpp_link_init(block.bytes() + 4, block.size() - 8U, &cfg, &l),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_init(nullptr, block.size(), &cfg, &l), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_init(block.data(), block.size(), nullptr, &l),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_init(block.data(), block.size(), &cfg, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Init, AbiMismatchIsReportedBeforeAnythingElse) {
  tpp_link_config cfg = Config();
  Block block(tpp_link_state_size(&cfg));
  tpp_link* l = nullptr;
  cfg.struct_size = 8;
  EXPECT_EQ(tpp_link_init(block.data(), block.size(), &cfg, &l), TPP_LINK_E_ABI_MISMATCH);
  cfg = Config();
  cfg.abi_version = 0x00030000U;
  EXPECT_EQ(tpp_link_init(block.data(), block.size(), &cfg, &l), TPP_LINK_E_ABI_MISMATCH);
  cfg = Config();
  cfg.channels = 99;
  EXPECT_EQ(tpp_link_init(block.data(), block.size(), &cfg, &l),
            TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Init, StartsClosedWithNothingAgreed) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link_peer_info info = {};
  info.struct_size = sizeof(info);
  info.abi_version = TPP_LINK_ABI_VERSION;
  ASSERT_EQ(tpp_link_get_peer_info(link.get(), &info), TPP_LINK_OK);
  EXPECT_EQ(info.struct_size, sizeof(info));
  EXPECT_EQ(info.state, static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(info.version, 0U);
  EXPECT_EQ(info.peer_max_packet, 0U);
  EXPECT_EQ(info.agreed_names, 0U);
  EXPECT_EQ(info.schemas_equal, 0U);
  EXPECT_EQ(info.tx_codec, -1);
  EXPECT_EQ(info.rx_codec, -1);
  EXPECT_EQ(tpp_link_next_deadline(link.get()), TPP_LINK_NO_DEADLINE);
}

TEST(Deinit, GivesTheMemoryBackZeroedExceptTheDeadMark) {
  const tpp_link_config cfg = Config();
  Block block(tpp_link_state_size(&cfg));
  tpp_link* l = nullptr;
  ASSERT_EQ(tpp_link_init(block.data(), block.size(), &cfg, &l), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_OK);
  const std::uint32_t mark =
      static_cast<std::uint32_t>(offsetof(tpp_link, session.state));
  for (std::uint32_t i = 0; i < block.size(); ++i) {
    ASSERT_EQ(block.bytes()[i],
              i == mark ? static_cast<std::uint32_t>(TPP_LINK_STATE_DEAD) : 0U)
        << i;
  }
  EXPECT_EQ(tpp_link_deinit(nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(Deinit, IsRefusedInsideACallback) {
  Link link;
  ASSERT_TRUE(link.ok());
  link.get()->session.flags |= TPP_LINK_SF_IN_CALLBACK;
  EXPECT_EQ(tpp_link_deinit(link.get()), TPP_LINK_E_BAD_STATE);
  link.get()->session.flags = 0;
}

TEST(PeerInfo, ReportsTheAgreementAndHonoursStructSize) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  l->session.state = TPP_LINK_STATE_OPEN;
  l->session.agreed_version = 1;
  l->session.peer_max_packet = 244;
  l->session.peer_max_message = 1024;
  l->session.peer_frag_window = 8;
  l->session.agreed_m = 3;
  l->session.flags |= TPP_LINK_SF_SCHEMA_OK;
  l->session.tx_codec = TPP_LINK_CODEC_PROTOBUF;
  l->session.rx_codec = TPP_LINK_CODEC_RAW;
  tpp_link_peer_info info = {};
  info.struct_size = sizeof(info);
  info.abi_version = TPP_LINK_ABI_VERSION;
  ASSERT_EQ(tpp_link_get_peer_info(l, &info), TPP_LINK_OK);
  EXPECT_EQ(info.state, static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  EXPECT_EQ(info.version, 1U);
  EXPECT_EQ(info.peer_max_packet, 244U);
  EXPECT_EQ(info.peer_max_message, 1024U);
  EXPECT_EQ(info.peer_frag_window, 8U);
  EXPECT_EQ(info.agreed_names, 3U);
  EXPECT_EQ(info.schemas_equal, 1U);
  EXPECT_EQ(info.tx_codec, TPP_LINK_CODEC_PROTOBUF);
  EXPECT_EQ(info.rx_codec, TPP_LINK_CODEC_RAW);
  EXPECT_EQ(tpp_link_get_state(l), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  // A caller with a bigger struct gets only the bytes the library knows; struct_size says
  // how many.
  struct Bigger {
    tpp_link_peer_info base;
    std::uint32_t tail[2];
  } big = {};
  big.base.struct_size = sizeof(big);
  big.base.abi_version = TPP_LINK_ABI_VERSION;
  big.tail[0] = 0x5A5A5A5AU;
  ASSERT_EQ(tpp_link_get_peer_info(l, &big.base), TPP_LINK_OK);
  EXPECT_EQ(big.base.struct_size, sizeof(tpp_link_peer_info));
  EXPECT_EQ(big.tail[0], 0x5A5A5A5AU);
  l->session.flags = 0;
  // A bad head and null arguments.
  info.struct_size = 8;
  EXPECT_EQ(tpp_link_get_peer_info(l, &info), TPP_LINK_E_ABI_MISMATCH);
  EXPECT_EQ(tpp_link_get_peer_info(l, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_get_peer_info(nullptr, &info), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_get_state(nullptr),
            static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
}

TEST(Counters, ComeOutInTheOrderOfTheStruct) {
  Link link;
  ASSERT_TRUE(link.ok());
  tpp_link* l = link.get();
  tpp_link_counters c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
#if TPP_LINK_COUNTERS
  tpp_link_cnt_inc(l, TPP_LINK_C_PACKETS_IN);
  tpp_link_cnt_inc(l, TPP_LINK_C_HANDLER_BAD_RESULT);
  tpp_link_cnt_inc(l, TPP_LINK_C_BAD_FORMAT);
  tpp_link_cnt_inc(l, TPP_LINK_C_BAD_FORMAT);
  tpp_link_cnt_inc(l, TPP_LINK_C_NOT_ESTABLISHED);
  tpp_link_cnt_inc(l, TPP_LINK_C_PROTOCOL);
  tpp_link_cnt_inc(l, TPP_LINK_C_REFUSED_NOT_OPEN);
  tpp_link_cnt_inc(l, TPP_LINK_C_REFUSED_BUSY);
  tpp_link_cnt_inc(l, 99);  // out of range: ignored
  EXPECT_EQ(tpp_link_get_counters(l, &c), TPP_LINK_OK);
  EXPECT_EQ(c.packets_in, 1U);
  EXPECT_EQ(c.packets_out, 0U);
  EXPECT_EQ(c.handler_bad_result, 1U);
  EXPECT_EQ(c.drop_bad_format, 2U);
  EXPECT_EQ(c.drop_not_established, 1U);
  EXPECT_EQ(c.drop_protocol, 1U);
  EXPECT_EQ(c.refused_not_open, 1U);
  EXPECT_EQ(c.refused_unknown_id, 0U);
  EXPECT_EQ(c.refused_busy, 1U);
  EXPECT_EQ(c.reserved, 0U);
#else
  c.packets_in = 7U;  // zeroed by the call even when the counters are built out
  EXPECT_EQ(tpp_link_get_counters(l, &c), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(c.packets_in, 0U);
  EXPECT_EQ(c.refused_busy, 0U);
#endif
  EXPECT_EQ(c.struct_size, sizeof(c));
  c.struct_size = 4;
  EXPECT_EQ(tpp_link_get_counters(l, &c), TPP_LINK_E_ABI_MISMATCH);
  EXPECT_EQ(tpp_link_get_counters(l, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
