// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/stub_test.cc The stub port: nothing is supported,
 * nothing is left behind (C and C++). @ingroup link_bluetooth */
#include <algorithm>
#include <cstring>

#include "link/drivers/bluetooth/bluetooth.hpp"
#include "link/drivers/bluetooth/connect.h"
#include "link/tests/support/host.h"
#include "link/tests/support/support.h"
#include "gtest/gtest.h"

namespace {

using tpp::link::Status;

constexpr tpp::link::Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};

/// True when every byte of c is zero, as a failed factory must leave it.
bool IsZero(const tpp_link_conn& c) {
  const auto* b = reinterpret_cast<const std::uint8_t*>(&c);
  return std::all_of(b, b + sizeof c, [](std::uint8_t x) { return x == 0; });
}

TEST(Stub, CAnswersUnsupportedFromConnectAndUseAndLeavesTheConnZero) {
  const tpp_link_config cfg = tpp_test::Config();
  const tpp_link_bluetooth_options opt = {TPP_LINK_HEAD(tpp_link_bluetooth_options)};
  tpp_test::Block block(tpp_link_bluetooth_memory_size(&cfg, &opt));
  tpp_link_conn conn;
  std::memset(&conn, 0xA5, sizeof conn);
  const int before = host_test::OpenDescriptors();
  EXPECT_EQ(
      tpp_link_bluetooth_connect(&conn, "stub", &opt, &cfg, block.data(), block.size()),
      TPP_LINK_E_UNSUPPORTED);
  EXPECT_TRUE(IsZero(conn));
  tpp_bt_port port = {};
  std::memset(&conn, 0xA5, sizeof conn);
  EXPECT_EQ(tpp_link_bluetooth_use(&conn, &port, &opt, &cfg, block.data(), block.size()),
            TPP_LINK_E_UNSUPPORTED);
  EXPECT_TRUE(IsZero(conn));
  EXPECT_EQ(tpp_link_bluetooth_register(&port, &opt), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(host_test::OpenDescriptors(), before);  // no signal left open
  EXPECT_EQ(
      tpp_link_bluetooth_connect(&conn, "stub", &opt, &cfg, block.data(), block.size()),
      TPP_LINK_E_UNSUPPORTED);  // the memory serves again
}

TEST(Stub, EveryFunctionOfThePortIsUnsupportedAndStopIsHarmless) {
  tpp_bt_port port = {};
  EXPECT_EQ(tpp_bt_port_register(&port, 1), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_bt_port_bind(&port, nullptr), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_bt_port_start(&port, "n"), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_bt_port_notify(&port, reinterpret_cast<const std::uint8_t*>("x"), 1),
            TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_bt_port_disconnect(&port), TPP_LINK_E_UNSUPPORTED);
  tpp_bt_port_stop(&port);
  EXPECT_EQ(tpp_bt_port_error(&port), 0);
}

TEST(Stub, CppConnectAndUseAreUnsupportedAndTheStorageStaysFree) {
  tpp::link::bluetooth::Memory<> memory;
  tpp::link::Storage<kLimits> storage;
  tpp_bt_port port = {};
  const tpp::link::Config config{.names = {.count = 2, .digest = 0x7E31},
                                 .codecs = {tpp::link::Codec::Raw}};
  const auto c = tpp::link::bluetooth::Connect(storage, memory, "stub", config);
  ASSERT_FALSE(c);
  EXPECT_EQ(c.status().value(), static_cast<std::int32_t>(Status::Unsupported));
  EXPECT_FALSE(storage.in_use());
  const auto u = tpp::link::bluetooth::Use(storage, memory, port, config);
  ASSERT_FALSE(u);
  EXPECT_EQ(u.status().value(), static_cast<std::int32_t>(Status::Unsupported));
  EXPECT_FALSE(storage.in_use());
}

}  // namespace
