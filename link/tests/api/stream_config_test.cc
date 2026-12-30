// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/api/stream_config_test.cc The streaming fields of tpp_link_config
 * (ABI 1.1, spec.md sections 3.4 and 13): stream_window 0..the build's maximum, reserved2
 * zero, and a 1.0 caller. @ingroup link_tests */
#include <cstddef>
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"
#include "tpp/link.h"
#include "tpp/link/core/options.h"

namespace {

using tpp_test::Config;

TEST(StreamConfig, ZeroIsTheDefaultAndMeansNoStreaming) {
  const tpp_link_config c = Config();
  EXPECT_EQ(c.stream_window, 0U);
  EXPECT_NE(tpp_link_state_size(&c), 0U);
}

TEST(StreamConfig, TheBuildsMaximumIsTheLimit) {
  tpp_link_config c = Config();
  const std::uint32_t base = tpp_link_state_size(&c);
  for (std::uint32_t w = 0; w <= 16U; ++w) {
    c.stream_window = w;
    if (w <= static_cast<std::uint32_t>(TPP_LINK_STREAM_WINDOW_MAX)) {
      EXPECT_EQ(tpp_link_state_size(&c), base)
          << "W " << w << " adds no byte to the state: only the call entries do";
    } else {
      EXPECT_EQ(tpp_link_state_size(&c), 0U)
          << "W " << w << " is above the maximum of the build";
    }
  }
  EXPECT_EQ(TPP_LINK_STREAM_WINDOW_MAX, tpp_test::kStreamingBuilt ? 15 : 0);
}

TEST(StreamConfig, Reserved2MustBeZero) {
  tpp_link_config c = Config();
  c.reserved2 = 1;
  EXPECT_EQ(tpp_link_state_size(&c), 0U);
}

TEST(StreamConfig, A10StructDoesNotCoverTheStreamingFields) {
  tpp_link_config c = Config();
  c.struct_size =
      offsetof(tpp_link_config, stream_window);  // the 1.0 size: what follows is not read
  c.stream_window = 99;
  c.reserved2 = 99;
  EXPECT_NE(tpp_link_state_size(&c), 0U);
}

TEST(StreamConfig, ALinkWithAWindowInitialises) {
  TPP_SKIP_WITHOUT_STREAMING();
  tpp_link_config c = Config();
  c.stream_window = 4;
  const tpp_test::Link link(c);
  EXPECT_TRUE(link.ok());
}

// The four functions of streaming on a link with no call: the local results of spec.md
// sections 6.7 and 7.7, in their order; a build without streaming: UNSUPPORTED.
TEST(StreamConfig, TheFunctionsOnALinkWithNoCall) {
  tpp_link_config c = Config();
  c.stream_window = tpp_test::kStreamingBuilt ? 2 : 0;
  tpp_test::Link link(c);
  ASSERT_TRUE(link.ok());
  const std::uint8_t p[1] = {1};
  const std::int32_t none =
      tpp_test::kStreamingBuilt ? TPP_LINK_E_NOT_FOUND : TPP_LINK_E_UNSUPPORTED;
  EXPECT_EQ(tpp_link_send_item(link.get(), 1, p, 1, 0), none);
  EXPECT_EQ(tpp_link_send_ritem(link.get(), 1, p, 1, 0), none);
  EXPECT_EQ(tpp_link_end(link.get(), 1, 0), none);
  EXPECT_EQ(tpp_link_consume(link.get(), TPP_LINK_SIDE_CALLER, 1, 1, 0), none);
  EXPECT_EQ(tpp_link_consume(link.get(), TPP_LINK_SIDE_CALLEE, 1, 1, 0), none);
  if (!tpp_test::kStreamingBuilt) {
    return;
  }
  EXPECT_EQ(tpp_link_consume(link.get(), TPP_LINK_SIDE_CALLER, 1, 0, 0),
            TPP_LINK_E_INVALID_ARGUMENT);  // n 0 first
  EXPECT_EQ(tpp_link_consume(link.get(), 2, 1, 1, 0),
            TPP_LINK_E_INVALID_ARGUMENT);  // no such side
  EXPECT_EQ(tpp_link_send_item(link.get(), 1, nullptr, 1, 0),
            TPP_LINK_E_INVALID_ARGUMENT);  // a length without bytes
}

}  // namespace
