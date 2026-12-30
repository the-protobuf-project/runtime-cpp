// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/order_test.cc The order at every entry point (api.md section
 * 4, rule 5): (1) the handle checks and BAD_STATE, (2) the due timers, (3) the arguments;
 * an INVALID_ARGUMENT leaves everything else unchanged. Also: a call that does not return
 * OK returns the call id 0 (api.md section 2). @ingroup link_tests */
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"

namespace {

using tpp_test::Hello;
using tpp_test::Rig;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint64_t kNoDeadline = TPP_LINK_NO_DEADLINE;

/// The arguments of a publish of message 32 on channel 1.
tpp_link_publish_args Publish() {
  tpp_link_publish_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 1;
  a.id = 32;
  return a;
}

/// The arguments of a call of method 32 on channel 1, with a deadline of a second.
tpp_link_call_args Call() {
  tpp_link_call_args a = {};
  a.struct_size = sizeof(a);
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.channel = 1;
  a.id = 32;
  a.deadline_ms = 1000;
  return a;
}

// A link in HELLO whose repeat timer is due at 1500, and the clock at 1500: a timer that
// runs shows as "no deadline" (its HELLO waits).
struct Due : Rig {
  Due() {
    Up(kMine);
    EXPECT_EQ(Take(), Hello(kMine, 0));
    EXPECT_EQ(tpp_link_next_deadline(l()), 1500U);
    now = 1500;
  }
  // The call returned INVALID_ARGUMENT after the due timers ran, and changed nothing
  // else.
  void Check(std::int32_t rc, const char* what) {
    EXPECT_EQ(rc, TPP_LINK_E_INVALID_ARGUMENT) << what;
    EXPECT_EQ(tpp_link_next_deadline(l()), kNoDeadline)
        << what << ": the due timers ran first";
    EXPECT_EQ(State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO)) << what;
    EXPECT_EQ(Take(), Hello(kMine, 0))
        << what << ": the HELLO of the timer, nothing else";
    EXPECT_TRUE(Take().empty()) << what;
  }
};

TEST(Order, InvalidArgumentsComeAfterTheDueTimers) {
  {
    Due r;
    r.Check(tpp_link_set_mtu(r.l(), 5, r.now), "set_mtu");
  }
  {
    Due r;
    r.Check(tpp_link_close(r.l(), 256, r.now), "close");
  }
  {
    Due r;
    r.Check(tpp_link_transport_up(r.l(), 0, r.now), "transport_up");
  }
  {
    Due r;
    tpp_link_publish_args a = Publish();
    a.flags = 0x80;
    r.Check(tpp_link_publish(r.l(), &a, r.now), "publish flags");
  }
  {
    Due r;
    r.Check(tpp_link_publish(r.l(), nullptr, r.now), "publish NULL");
  }
  {
    Due r;
    tpp_link_call_args a = Call();
    a.deadline_ms = 0;
    std::uint32_t id = 99;
    r.Check(tpp_link_call(r.l(), &a, &id, r.now), "call");
    EXPECT_EQ(id, 0U) << "the id is 0 when the result is not OK";
  }
  {
    Due r;
    r.Check(tpp_link_reply(r.l(), 1, 17, nullptr, 0, r.now), "reply");
  }
  {
    Due r;
    std::uint32_t n = 5;
    std::uint8_t unit[64];
    EXPECT_EQ(tpp_link_poll_send(r.l(), unit, sizeof(unit), nullptr, r.now),
              TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_link_next_deadline(r.l()), kNoDeadline);
    EXPECT_EQ(tpp_link_poll_send(r.l(), nullptr, 0, &n, r.now),
              TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(n, 0U);
  }
}

TEST(Order, ADeadHandleIsBadStateBeforeTheArguments) {
  Rig r;
  r.Up(kMine);
  ASSERT_EQ(tpp_link_deinit(r.l()), TPP_LINK_OK);
  const tpp_link_call_args call = Call();
  std::uint32_t id = 99, n = 5;
  EXPECT_EQ(tpp_link_set_mtu(r.l(), 5, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_close(r.l(), 256, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_transport_up(r.l(), 0, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_publish(r.l(), nullptr, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_call(r.l(), nullptr, nullptr, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_call(r.l(), &call, &id, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(id, 0U) << "no id for a result that is not OK";
  EXPECT_EQ(tpp_link_reply(r.l(), 1, 99, nullptr, 3, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_poll_send(r.l(), nullptr, 0, &n, r.now), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_poll_send(r.l(), nullptr, 0, nullptr, r.now), TPP_LINK_E_BAD_STATE);
}

TEST(Order, InsideACallbackTheEntryPointsThatRunTimersAreBadStateBeforeTheArguments) {
  Rig r;
  r.Establish(kMine, 0xA1B2C3D4U);
  std::vector<std::int32_t> rc;
  r.in_event = [&r, &rc]() {
    tpp_link_publish_args a = Publish();
    a.flags = 0x80;
    std::uint8_t unit[64];
    rc = {tpp_link_set_mtu(r.l(), 5, r.now),
          tpp_link_close(r.l(), 256, r.now),
          tpp_link_transport_up(r.l(), 0, r.now),
          tpp_link_transport_down(r.l(), r.now),
          tpp_link_poll_send(r.l(), unit, 0, nullptr, r.now),
          tpp_link_publish(r.l(), &a,
                           r.now)};  // allowed in a callback: the argument check answers
  };
  r.now += 10000;
  EXPECT_EQ(tpp_link_tick(r.l(), r.now),
            TPP_LINK_OK);  // setup_timeout: EV_LOST is reported from inside
  ASSERT_EQ(rc.size(), 6U);
  for (std::size_t i = 0; i < 5; ++i) {
    EXPECT_EQ(rc[i], TPP_LINK_E_BAD_STATE) << i;
  }
  EXPECT_EQ(rc[5], TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
