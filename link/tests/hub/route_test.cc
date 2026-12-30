// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/hub/route_test.cc Routing of messages, requests and items
 * (generator.md section 12.13.3): the first answer other than UNKNOWN_ID wins, an item
 * goes to the service that holds the call. @ingroup link_tests */
#include "link/tests/hub/rig.h"
#include "tpp/link/core/options.h"

namespace {

using hubtest::Fake;
using hubtest::Item;
using hubtest::Msg;
using hubtest::Req;
using hubtest::Table;

// A hub with the table of the tests, filled into cfg.
struct Rig {
  Rig() : table(Table()) {}
  // Attaches the services in the order given, then fills.
  void Fill(std::initializer_list<Fake*> services) {
    for (Fake* s : services) {
      ASSERT_EQ(s->Attach(hub, table), TPP_LINK_OK);
    }
    ASSERT_EQ(tpp_link_hub_fill(&hub, &cfg), TPP_LINK_OK);
  }
  tpp_link_hub hub = {};
  tpp_link_table table;
  tpp_link_config cfg = hubtest::Cfg();
};

TEST(HubRoute, TheFirstAnswerOtherThanUnknownIdWinsAndTheRestAreNotAsked) {
  Rig rig;
  Fake a("a"), b("b"), c("c");
  a.model.messages = b.model.messages = {
      32};  // two services claim the id: the first in the list answers
  a.model.requests = b.model.requests = {33};
  a.model.answer =
      TPP_LINK_E_NO_HANDLER;  // it owns the id and does not receive it: that answer wins
  b.model.answer = TPP_LINK_OK;
  rig.Fill({&c, &a, &b});
  const tpp_link_message m = Msg(32);
  EXPECT_EQ(rig.cfg.on_message(rig.cfg.user, &m), TPP_LINK_E_NO_HANDLER);
  const tpp_link_request r = Req(33);
  EXPECT_EQ(rig.cfg.on_request(rig.cfg.user, &r), TPP_LINK_E_NO_HANDLER);
  EXPECT_EQ(c.model.asked.size(), 2U);  // c was asked first and said UNKNOWN_ID
  EXPECT_EQ(a.model.got.size(), 2U);
  EXPECT_TRUE(b.model.asked.empty());  // b was never asked
}

TEST(HubRoute, AnIdNoServiceTakesIsUnknownIdAndEveryServiceWasAskedOnce) {
  Rig rig;
  Fake a, b;
  a.model.messages = {32};
  b.model.messages = {34};
  rig.Fill({&a, &b});
  const tpp_link_message m = Msg(37);
  EXPECT_EQ(rig.cfg.on_message(rig.cfg.user, &m), TPP_LINK_E_UNKNOWN_ID);
  const tpp_link_request r = Req(37, 5);
  EXPECT_EQ(rig.cfg.on_request(rig.cfg.user, &r), TPP_LINK_E_UNKNOWN_ID);
  EXPECT_EQ(a.model.asked, (std::vector<std::uint32_t>{37, 37}));
  EXPECT_EQ(b.model.asked, (std::vector<std::uint32_t>{37, 37}));
}

TEST(HubRoute, AServiceWithNoOperationsAnswersAsOneThatOwnsNothing) {
  Rig rig;
  Fake a;
  a.model.messages = {32};
  static const tpp_link_hub_ops none = {};
  tpp_link_hub_node empty = {};
  ASSERT_EQ(tpp_link_hub_attach(&rig.hub, &empty, &rig.table, &none, 0), TPP_LINK_OK);
  ASSERT_EQ(a.Attach(rig.hub, rig.table), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_hub_fill(&rig.hub, &rig.cfg), TPP_LINK_OK);
  const tpp_link_message m = Msg(32);
  const tpp_link_request r = Req(33);
  const tpp_link_item it = Item(1);
  const tpp_link_event e = hubtest::Event(TPP_LINK_EV_CALL_CANCELLED, 1);
  EXPECT_EQ(rig.cfg.on_message(rig.cfg.user, &m), TPP_LINK_OK);
  EXPECT_EQ(rig.cfg.on_request(rig.cfg.user, &r), TPP_LINK_E_UNKNOWN_ID);
  rig.cfg.on_event(rig.cfg.user, &e);  // no owner, no operation to call: nothing happens
  EXPECT_EQ(tpp_link_hub_poll(&rig.hub, 1), 0);
  if (TPP_LINK_STREAMING) {
    EXPECT_EQ(rig.cfg.on_item(rig.cfg.user, &it), TPP_LINK_E_NO_HANDLER);
  }
}

// Two services with the same call id open in both ends at once: 7 is served by a (callee)
// and issued by b (caller), 9 the other way round.
TEST(HubRoute, AnItemGoesToTheServiceThatHoldsTheCallOnThatSide) {
  if (!TPP_LINK_STREAMING) {
    GTEST_SKIP() << "built with TPP_LINK_STREAMING=0: the item paths are out";
  }
  Rig rig;
  Fake a, b;
  a.model.callee = {7};
  a.model.caller = {9};
  b.model.callee = {9};
  b.model.caller = {7};
  a.model.answer = TPP_LINK_OK;
  b.model.answer = TPP_LINK_E_BUSY;  // told apart by the answer
  rig.Fill({&a, &b});
  const tpp_link_item seven = Item(7), nine = Item(9);
  EXPECT_EQ(rig.cfg.on_item(rig.cfg.user, &seven),
            TPP_LINK_OK);  // an ITEM of call 7 reaches the callee: a
  EXPECT_EQ(rig.cfg.on_ritem(rig.cfg.user, &seven),
            TPP_LINK_E_BUSY);  // an RITEM of call 7 reaches the caller: b
  EXPECT_EQ(rig.cfg.on_item(rig.cfg.user, &nine),
            TPP_LINK_E_BUSY);  // the other way for call 9
  EXPECT_EQ(rig.cfg.on_ritem(rig.cfg.user, &nine), TPP_LINK_OK);
  EXPECT_EQ(a.model.got, (std::vector<std::uint32_t>{7, 9}));
  EXPECT_EQ(b.model.got, (std::vector<std::uint32_t>{7, 9}));
}

TEST(HubRoute, AnItemOfNoServiceIsNoHandlerAndTheOrderOfAttachDoesNotMatter) {
  if (!TPP_LINK_STREAMING) {
    GTEST_SKIP() << "built with TPP_LINK_STREAMING=0: the item paths are out";
  }
  for (const bool a_first : {true, false}) {
    Rig rig;
    Fake a, b;
    a.model.callee = {7};
    b.model.caller = {7};
    b.model.answer = TPP_LINK_E_BUSY;
    if (a_first) {
      rig.Fill({&a, &b});
    } else {
      rig.Fill({&b, &a});
    }
    const tpp_link_item seven = Item(7), eight = Item(8);
    EXPECT_EQ(rig.cfg.on_item(rig.cfg.user, &seven), TPP_LINK_OK);
    EXPECT_EQ(rig.cfg.on_ritem(rig.cfg.user, &seven), TPP_LINK_E_BUSY);
    EXPECT_EQ(rig.cfg.on_item(rig.cfg.user, &eight),
              TPP_LINK_E_NO_HANDLER);  // not held by any service: not NOT_FOUND, which
                                       // the core counts as a bad result
    EXPECT_EQ(rig.cfg.on_ritem(rig.cfg.user, &eight), TPP_LINK_E_NO_HANDLER);
  }
}

}  // namespace
