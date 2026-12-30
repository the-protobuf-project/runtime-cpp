// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/hub/fill_test.cc What tpp_link_hub_fill writes, what it refuses and
 * leaves untouched, and what it does when it runs again (generator.md section 12.13.3).
 * @ingroup link_tests */
#include <cstddef>
#include <cstring>

#include "link/tests/hub/rig.h"
#include "tpp/link/core/options.h"

namespace {

using hubtest::Fake;
using hubtest::Table;

// A hub with one service of the test table; window is the need of the service.
struct One {
  explicit One(std::uint32_t window = 0) {
    EXPECT_EQ(a.Attach(hub, table, window), TPP_LINK_OK);
  }
  tpp_link_hub hub = {};
  tpp_link_table table = Table();
  Fake a;
};

TEST(HubFill, WritesTheTableTheCallbacksAndTheUserAndFreezes) {
  One one(1);
  tpp_link_config cfg = hubtest::Cfg();
  cfg.max_message = 256;
  ASSERT_EQ(tpp_link_hub_fill(&one.hub, &cfg), TPP_LINK_OK);
  EXPECT_EQ(cfg.names_count, 6U);
  EXPECT_EQ(cfg.names_digest, 0x66U);
  EXPECT_EQ(cfg.schema_digest, 0xa5a5U);
  EXPECT_EQ(cfg.names_prefix_digests, hubtest::kPrefix);
  EXPECT_EQ(cfg.codecs, hubtest::kCodecs);
  EXPECT_EQ(cfg.codecs_len, 1U);
  EXPECT_NE(cfg.on_message, nullptr);
  EXPECT_NE(cfg.on_request, nullptr);
  EXPECT_NE(cfg.on_event, nullptr);
  EXPECT_EQ(cfg.user, &one.hub);
  EXPECT_EQ(cfg.channels, 3U);  // what the application set stays: the hub writes the
                                // table and the callbacks only
  EXPECT_EQ(cfg.max_message, 256U);
  EXPECT_NE(one.hub.frozen, 0U);
#if TPP_LINK_STREAMING
  EXPECT_NE(cfg.on_item, nullptr);
  EXPECT_NE(cfg.on_ritem, nullptr);
  EXPECT_EQ(cfg.stream_window, 1U);
#else
  EXPECT_EQ(cfg.on_item,
            nullptr);  // the item paths are out of this build, and so is the window
  EXPECT_EQ(cfg.on_ritem, nullptr);
  EXPECT_EQ(cfg.stream_window, 0U);
#endif
}

TEST(HubFill, EachCallbackOrUserAlreadySetIsRefusedAndTheConfigStaysAsItWas) {
  One one;
  const auto message = [](void*, const tpp_link_message*) { return 0; };
  const auto request = [](void*, const tpp_link_request*) { return 0; };
  const auto item = [](void*, const tpp_link_item*) { return 0; };
  const auto event = [](void*, const tpp_link_event*) {};
  int user = 0;
  for (int field = 0; field < 6; field++) {
    tpp_link_config cfg = hubtest::Cfg();
    switch (field) {
      case 0:
        cfg.on_message = message;
        break;
      case 1:
        cfg.on_request = request;
        break;
      case 2:
        cfg.on_item = item;
        break;
      case 3:
        cfg.on_ritem = item;
        break;
      case 4:
        cfg.on_event = event;
        break;
      default:
        cfg.user = &user;
        break;
    }
    const tpp_link_config before = cfg;
    EXPECT_EQ(tpp_link_hub_fill(&one.hub, &cfg), TPP_LINK_E_INVALID_ARGUMENT) << field;
    EXPECT_EQ(std::memcmp(&cfg, &before, sizeof cfg), 0) << field;
    EXPECT_EQ(one.hub.frozen, 0U) << field;  // a refusal freezes nothing
  }
}

TEST(HubFill, OtherRefusalsLeaveTheConfigUntouchedToo) {
  tpp_link_hub empty = {};
  One one;
  tpp_link_config cfg = hubtest::Cfg();
  const tpp_link_config before = cfg;
  EXPECT_EQ(tpp_link_hub_fill(nullptr, &cfg), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_hub_fill(&one.hub, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_hub_fill(&empty, &cfg),
            TPP_LINK_E_INVALID_ARGUMENT);  // a hub with no service
  EXPECT_EQ(empty.frozen, 0U);
  tpp_link_config old = cfg;
  old.struct_size = static_cast<std::uint32_t>(
      offsetof(tpp_link_config,
               codecs_len));  // does not cover codecs_len: the hub would write past it
  EXPECT_EQ(tpp_link_hub_fill(&one.hub, &old), TPP_LINK_E_ABI_MISMATCH);
  tpp_link_config major = cfg;
  major.abi_version = 0x00020000u;
  EXPECT_EQ(tpp_link_hub_fill(&one.hub, &major), TPP_LINK_E_ABI_MISMATCH);
  EXPECT_EQ(std::memcmp(&cfg, &before, sizeof cfg), 0);
  EXPECT_EQ(old.names_count, 0U);
  EXPECT_EQ(major.names_count, 0U);
  EXPECT_EQ(one.hub.frozen, 0U);
}

TEST(HubFill, AgainOnAFrozenHubWritesTheSameNumbers) {
  One one(2);
  tpp_link_config first = hubtest::Cfg(), second = hubtest::Cfg();
  ASSERT_EQ(tpp_link_hub_fill(&one.hub, &first), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_hub_fill(&one.hub, &second), TPP_LINK_OK);
  EXPECT_EQ(std::memcmp(&first, &second, sizeof first), 0);
  EXPECT_EQ(tpp_link_hub_fill(&one.hub, &first),
            TPP_LINK_E_INVALID_ARGUMENT);  // a config the hub has filled has callbacks:
                                           // refused as any other
}

TEST(HubFill, TheWindowIsTheHighestNeedAndNeverLowersTheConfigs) {
  if (!TPP_LINK_STREAMING) {
    GTEST_SKIP() << "built with TPP_LINK_STREAMING=0: the hub leaves the window alone";
  }
  tpp_link_hub hub = {};
  const tpp_link_table table = Table();
  Fake a, b, c;
  ASSERT_EQ(a.Attach(hub, table, 1), TPP_LINK_OK);
  ASSERT_EQ(b.Attach(hub, table, 3), TPP_LINK_OK);
  ASSERT_EQ(c.Attach(hub, table, 0), TPP_LINK_OK);
  tpp_link_config none = hubtest::Cfg(), five = hubtest::Cfg();
  five.stream_window = 5;
  ASSERT_EQ(tpp_link_hub_fill(&hub, &none), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_hub_fill(&hub, &five), TPP_LINK_OK);
  EXPECT_EQ(none.stream_window, 3U);
  EXPECT_EQ(five.stream_window, 5U);
}

}  // namespace
