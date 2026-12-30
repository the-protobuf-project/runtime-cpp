// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/hub/attach_test.cc Attaching services to the hub: the order does not
 * matter, and every refusal is INVALID_ARGUMENT and changes nothing (generator.md
 * section 12.13.3). @ingroup link_tests */
#include <algorithm>
#include <cstddef>
#include <cstring>

#include "link/tests/hub/rig.h"
#include "tpp/link/core/options.h"

namespace {

using hubtest::Fake;
using hubtest::Msg;
using hubtest::Req;
using hubtest::Table;

TEST(HubAttach, TheOrderOfAttachChangesNoRoute) {
  const tpp_link_table table = Table();
  int order[3] = {0, 1, 2};
  do {
    tpp_link_hub hub = {};
    Fake svc[3];
    svc[0].model.messages = {32};
    svc[0].model.requests = {33};
    svc[1].model.messages = {34};
    svc[1].model.requests = {35};
    svc[1].model.answer = TPP_LINK_E_BUSY;
    svc[2].model.messages = {36};
    svc[2].model.answer =
        TPP_LINK_E_NO_HANDLER;  // owns the id, does not receive it: that answer wins
    for (const int i : order) {
      ASSERT_EQ(svc[i].Attach(hub, table), TPP_LINK_OK);
    }
    tpp_link_config cfg = hubtest::Cfg();
    ASSERT_EQ(tpp_link_hub_fill(&hub, &cfg), TPP_LINK_OK);
    tpp_link_message m = Msg(32);
    tpp_link_request r = Req(33);
    EXPECT_EQ(cfg.on_message(cfg.user, &m), TPP_LINK_OK);
    m = Msg(34);
    EXPECT_EQ(cfg.on_message(cfg.user, &m), TPP_LINK_E_BUSY);
    m = Msg(36);
    EXPECT_EQ(cfg.on_message(cfg.user, &m), TPP_LINK_E_NO_HANDLER);
    m = Msg(37);  // the sixth id of the table: owned by none, a removed one
    EXPECT_EQ(cfg.on_message(cfg.user, &m), TPP_LINK_E_UNKNOWN_ID);
    EXPECT_EQ(cfg.on_request(cfg.user, &r), TPP_LINK_OK);
    r = Req(35);
    EXPECT_EQ(cfg.on_request(cfg.user, &r), TPP_LINK_E_BUSY);
    r = Req(37);
    EXPECT_EQ(cfg.on_request(cfg.user, &r), TPP_LINK_E_UNKNOWN_ID);
    r = Req(99);  // an id of no table at all
    EXPECT_EQ(cfg.on_request(cfg.user, &r), TPP_LINK_E_UNKNOWN_ID);
  } while (std::next_permutation(order, order + 3));
}

TEST(HubAttach, EveryRefusalIsInvalidArgumentAndChangesNothing) {
  tpp_link_hub hub = {}, other = {};
  Fake a, b, c;
  const tpp_link_table table = Table();
  EXPECT_EQ(tpp_link_hub_attach(nullptr, &a.svc.node, &table, hubtest::Ops(), 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_hub_attach(&hub, nullptr, &table, hubtest::Ops(), 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_hub_attach(&hub, &a.svc.node, nullptr, hubtest::Ops(), 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_hub_attach(&hub, &a.svc.node, &table, nullptr, 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  tpp_link_table small = Table();
  small.struct_size = static_cast<std::uint32_t>(
      offsetof(tpp_link_table, codecs_len));  // does not cover what the hub reads
  EXPECT_EQ(a.Attach(hub, small), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_TRUE(a.Loose());
  EXPECT_EQ(hub.head, nullptr);  // and nothing was kept by the hub either
  EXPECT_EQ(hub.table, nullptr);
  ASSERT_EQ(a.Attach(hub, table, 1), TPP_LINK_OK);
  EXPECT_EQ(a.Attach(hub, table),
            TPP_LINK_E_INVALID_ARGUMENT);  // attached twice, to this hub
  EXPECT_EQ(a.Attach(other, table), TPP_LINK_E_INVALID_ARGUMENT);  // and to another one
  EXPECT_EQ(other.head, nullptr);
  const tpp_link_table tables[3] = {
      Table(5), Table(6, 0x67),
      Table(6, 0x66, 0xa5a6)};  // the count, the names digest, the schema digest differ
  for (const tpp_link_table& t : tables) {
    EXPECT_EQ(b.Attach(hub, t, 9), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_TRUE(b.Loose());
  }
  EXPECT_EQ(hub.window, 1U);  // the refused service's need was not taken
  EXPECT_EQ(hub.table, &table);
  const tpp_link_table same =
      Table();  // another object with the same numbers is the same table
  EXPECT_EQ(b.Attach(hub, same, 3), TPP_LINK_OK);
  EXPECT_EQ(hub.window, 3U);
  tpp_link_config cfg = hubtest::Cfg();
  ASSERT_EQ(tpp_link_hub_fill(&hub, &cfg), TPP_LINK_OK);
  EXPECT_EQ(c.Attach(hub, table),
            TPP_LINK_E_INVALID_ARGUMENT);  // a frozen hub takes no service
  EXPECT_TRUE(c.Loose());
  EXPECT_EQ(tpp_link_hub_poll(&hub, 1), 0);  // the list holds a and b only
  EXPECT_EQ(a.model.polls, 1);
  EXPECT_EQ(b.model.polls, 1);
  EXPECT_EQ(c.model.polls, 0);
}

TEST(HubAttach, TheListIsInTheOrderOfAttachWhateverTheNumberOfServices) {
  tpp_link_hub hub = {};
  const tpp_link_table table = Table();
  hubtest::Log log;
  Fake svc[5];
  for (int i = 0; i < 5; i++) {
    svc[i].model.name = std::string(1, static_cast<char>('a' + i));
    svc[i].model.log = &log;
  }
  for (const int i : {3, 0, 4, 1, 2}) {
    ASSERT_EQ(svc[i].Attach(hub, table), TPP_LINK_OK);
  }
  tpp_link_config cfg = hubtest::Cfg();
  ASSERT_EQ(tpp_link_hub_fill(&hub, &cfg), TPP_LINK_OK);
  const tpp_link_event e = hubtest::Event(TPP_LINK_EV_OPEN, 6);
  cfg.on_event(cfg.user, &e);
  EXPECT_EQ(
      log, (hubtest::Log{
               "d:1", "a:1", "e:1", "b:1",
               "c:1"}));  // a session event reaches every service, in the order of attach
}

TEST(HubAttach, TheHookIsRefusedWhenNothingIsToBeStored) {
  tpp_link_hub hub = {};
  const auto fn = [](void*, const tpp_link_event*) {};
  EXPECT_EQ(tpp_link_hub_on_event(nullptr, fn, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_hub_on_event(&hub, nullptr, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(hub.hook, nullptr);
  int user = 0;
  EXPECT_EQ(tpp_link_hub_on_event(&hub, fn, &user), TPP_LINK_OK);
  EXPECT_EQ(hub.hook_user, &user);
  EXPECT_EQ(tpp_link_hub_on_event(&hub, fn, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);  // one hook only
  EXPECT_EQ(hub.hook_user, &user);
  tpp_link_hub frozen = {};
  Fake a;
  const tpp_link_table table = Table();
  ASSERT_EQ(a.Attach(frozen, table), TPP_LINK_OK);
  tpp_link_config cfg = hubtest::Cfg();
  ASSERT_EQ(tpp_link_hub_fill(&frozen, &cfg), TPP_LINK_OK);
  EXPECT_EQ(tpp_link_hub_on_event(&frozen, fn, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);  // after fill
  EXPECT_EQ(frozen.hook, nullptr);
}

}  // namespace
