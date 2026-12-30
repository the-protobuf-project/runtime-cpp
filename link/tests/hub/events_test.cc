// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/hub/events_test.cc Events and poll through the hub (generator.md
 * sections 12.13.3 and 12.13.5): a call event goes to its owner, a session event to every
 * service, and the hook of the application runs last, once for every event.
 * @ingroup link_tests */
#include "link/tests/hub/rig.h"

namespace {

using hubtest::Event;
using hubtest::Fake;
using hubtest::Table;

// Three services with a log, a hook that writes into the same log, and the config the hub
// filled.
struct Rig {
  Rig() : a("a", &log), b("b", &log), c("c", &log) {}
  // Attaches the services in the order a, b, c and fills; the hook is stored first.
  void Fill() {
    ASSERT_EQ(tpp_link_hub_on_event(&hub, Hook, this), TPP_LINK_OK);
    for (Fake* s : {&a, &b, &c}) {
      ASSERT_EQ(s->Attach(hub, table), TPP_LINK_OK);
    }
    ASSERT_EQ(tpp_link_hub_fill(&hub, &cfg), TPP_LINK_OK);
  }
  // The hook of the application: it writes "hook:code" and counts.
  static void Hook(void* user, const tpp_link_event* e) {
    Rig* rig = static_cast<Rig*>(user);
    rig->log.push_back("hook:" + std::to_string(e->code));
    rig->hooked++;
  }
  // The core raises an event.
  void Raise(std::uint32_t code, std::int32_t arg = 0) {
    const tpp_link_event e = Event(code, arg);
    cfg.on_event(cfg.user, &e);
  }
  hubtest::Log log;
  tpp_link_hub hub = {};
  tpp_link_table table = Table();
  tpp_link_config cfg = hubtest::Cfg();
  Fake a, b, c;
  int hooked = 0;
};

TEST(HubEvents, ASessionEventReachesEveryServiceInOrderAndTheHookLast) {
  Rig rig;
  rig.Fill();
  for (const int code : {TPP_LINK_EV_OPEN, TPP_LINK_EV_CAN_SEND, TPP_LINK_EV_NAMES_DIFFER,
                         TPP_LINK_EV_SCHEMAS_DIFFER, TPP_LINK_EV_INCOMPATIBLE,
                         TPP_LINK_EV_NO_CODEC, TPP_LINK_EV_NOT_OPEN}) {
    rig.log.clear();
    rig.Raise(static_cast<std::uint32_t>(code));
    const std::string c = std::to_string(code);
    EXPECT_EQ(rig.log, (hubtest::Log{"a:" + c, "b:" + c, "c:" + c, "hook:" + c}));
  }
  EXPECT_EQ(rig.hooked, 7);  // once for each
}

TEST(HubEvents, ACallEventGoesToItsOwnerOnlyAndAnUnownedOneToTheHookAlone) {
  Rig rig;
  rig.b.model.callee = {7, 8};
  rig.c.model.callee = {9};
  rig.Fill();
  for (const int code : {TPP_LINK_EV_CALL_CANCELLED, TPP_LINK_EV_CALL_EXPIRED,
                         TPP_LINK_EV_REQUEST_END, TPP_LINK_EV_STREAM_FAILED}) {
    rig.log.clear();
    rig.c.model.callee = {
        9};  // an ended call is gone from the slots, so it is held again for each event
    const std::string c = std::to_string(code);
    rig.Raise(static_cast<std::uint32_t>(code), 9);
    EXPECT_EQ(rig.log, (hubtest::Log{"c:" + c, "hook:" + c}));
    rig.log.clear();
    rig.Raise(static_cast<std::uint32_t>(code), 55);  // a call that no service holds
    EXPECT_EQ(rig.log, (hubtest::Log{"hook:" + c}));
  }
  EXPECT_TRUE(rig.a.model.events.empty());
  EXPECT_EQ(rig.b.model.events.size(), 0U);
  EXPECT_EQ(rig.hooked, 8);
}

TEST(HubEvents, ALostSessionEndsEveryOpenServedCallOnceInWhicheverServiceHoldsIt) {
  Rig rig;
  rig.a.model.callee = {1, 2};
  rig.b.model.callee = {1};  // the same call id as in a: the core numbers its two tables
                             // apart, and so do the services
  rig.c.model.caller = {5};  // an issued call is not a served stream: nothing to end
  rig.Fill();
  rig.Raise(TPP_LINK_EV_CALL_CANCELLED, 2);  // a call of a ends by itself first
  EXPECT_EQ(rig.a.model.ended, 1);
  rig.Raise(TPP_LINK_EV_LOST, TPP_LINK_LOST_CLOSE);
  EXPECT_EQ(rig.a.model.ended, 2);
  EXPECT_EQ(rig.b.model.ended, 1);
  EXPECT_EQ(rig.c.model.ended, 0);
  rig.Raise(TPP_LINK_EV_LOST, TPP_LINK_LOST_CLOSE);  // a second loss ends nothing again
  EXPECT_EQ(rig.a.model.ended + rig.b.model.ended + rig.c.model.ended, 3);
  EXPECT_EQ(rig.hooked, 3);
}

TEST(HubEvents, WithoutAHookTheServicesStillGetTheirEvents) {
  tpp_link_hub hub = {};
  Fake a("a");
  const tpp_link_table table = Table();
  ASSERT_EQ(a.Attach(hub, table), TPP_LINK_OK);
  tpp_link_config cfg = hubtest::Cfg();
  ASSERT_EQ(tpp_link_hub_fill(&hub, &cfg), TPP_LINK_OK);
  const tpp_link_event e = Event(TPP_LINK_EV_OPEN, 6);
  cfg.on_event(cfg.user, &e);
  EXPECT_EQ(a.model.events.size(), 1U);
}

TEST(HubPoll, RunsEveryServiceAndIsNonZeroWhenAnyDidSomething) {
  Rig rig;
  rig.Fill();
  EXPECT_EQ(tpp_link_hub_poll(&rig.hub, 10), 0);
  EXPECT_EQ(rig.a.model.polls + rig.b.model.polls + rig.c.model.polls, 3);
  rig.a.model.poll_result = 1;  // the first returns non-zero: the others still run
  rig.c.model.poll_result = 4;
  EXPECT_EQ(tpp_link_hub_poll(&rig.hub, 11), 1);
  EXPECT_EQ(rig.a.model.polls, 2);
  EXPECT_EQ(rig.b.model.polls, 2);
  EXPECT_EQ(rig.c.model.polls, 2);
  rig.a.model.poll_result = 0;
  rig.c.model.poll_result = 0;
  rig.b.model.poll_result = TPP_LINK_E_BUSY;  // any non-zero counts
  EXPECT_EQ(tpp_link_hub_poll(&rig.hub, 12), 1);
  EXPECT_EQ(tpp_link_hub_poll(nullptr, 12), 0);
  tpp_link_hub empty = {};
  EXPECT_EQ(tpp_link_hub_poll(&empty, 12), 0);
}

}  // namespace
