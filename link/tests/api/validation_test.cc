// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/validation_test.cc The validation of a configuration (api.md
 * section 2, tpp_link_config) and its ABI head (section 3). @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"

namespace {

using tpp_test::Config;

TEST(Validation, RefusesWhatApiSection2Forbids) {
  const tpp_link_config ok = Config();
  EXPECT_NE(tpp_link_state_size(&ok), 0U);
  EXPECT_EQ(tpp_link_state_size(nullptr), 0U);
  EXPECT_EQ(tpp_link_wire_unit_size(nullptr), 0U);
  tpp_link_config c = ok;
  c.channels = 17;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.channels = 16;
  EXPECT_NE(tpp_link_state_size(&c), 0U);
  c = ok;
  c.max_message = 65536;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.rx_slots = 256;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.tx_slots = 256;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.max_calls = 256;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.frag_window = 256;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.max_packet = 19;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.max_packet = 0;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.max_packet = 65536;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.mtu = 19;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.mtu = 65536;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.names_count = 12257;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.names_count = 12256;
  EXPECT_NE(tpp_link_state_size(&c), 0U);
}

TEST(Validation, CodecsFlagsAndReservedFields) {
  const tpp_link_config ok = Config();
  tpp_link_config c = ok;
  c.codecs = nullptr;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.codecs_len = 0;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.codecs_len = 9;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.transport_flags = 0x10U;  // an unknown fact
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.reserved = 1;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.retries = 256;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.ack_timeout_ms = 65536;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.reassembly_timeout_ms = 65536;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.setup_timeout_ms = 0x80000000U;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
}

TEST(Validation, ACrcDatagramNeedsAUnitOf24) {
  TPP_SKIP_WITHOUT_STREAM();
  tpp_link_config c =
      Config(TPP_LINK_T_BOUNDARIES);  // not ordered, not intact: the CRC trailer is added
  c.mtu = 23;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c.mtu = 24;
  EXPECT_NE(tpp_link_state_size(&c), 0U);
  c = Config(0);  // a stream counts packet bytes only: 20 is enough
  c.mtu = 20;
  EXPECT_NE(tpp_link_state_size(&c), 0U);
}

TEST(Abi, ConfigHeadIsChecked) {
  const tpp_link_config ok = Config();
  tpp_link_config c = ok;
  c.struct_size = sizeof(c) - 1U;  // the 1.0 struct plus part of an appended field: the
                                   // part is not read, the config is still a 1.0 config
  EXPECT_NE(tpp_link_state_size(&c), 0U);
  c.struct_size = offsetof(tpp_link_config, stream_window) - 1U;  // below the 1.0 size
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.abi_version = 0x00020000U;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c.abi_version = 0U;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
  c = ok;
  c.abi_version = 0x00010007U;  // a newer minor of the same major is accepted
  EXPECT_NE(tpp_link_state_size(&c), 0U);
  struct Bigger {
    tpp_link_config base;
    std::uint32_t added[2];
  } big = {ok, {0U, 0U}};
  big.base.struct_size =
      sizeof(big);  // a newer caller: the library reads only what it knows
  EXPECT_EQ(tpp_link_state_size(&big.base), tpp_link_state_size(&ok));
}

}  // namespace
