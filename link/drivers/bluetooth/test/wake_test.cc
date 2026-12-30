// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/wake_test.cc The wake of the Bluetooth binding
 * (api.md section 7.2): tpp_link_conn_wake wakes the signal that tpp_bt_post wakes, so
 * the wait that sleeps ends, and one that comes next returns at once; the cases are those
 * every transport passes (conn/wake_cases.h), over the fake stack.
 * @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/rig.h"
#include "link/drivers/conn/wake_cases.h"

namespace {

using bttest::Rig;
using wake_cases::Took;

/// The tests of the wait and the wake of the conn.
class Wake : public bttest::BtTest {
 protected:
  // The cases take a wait and a wake over the conn of a rig.
  static std::int32_t Wait(Rig& r, std::uint64_t t) {
    return tpp_link_conn_wait(&r.conn, t);
  }
  static std::int32_t Wakes(Rig& r) {
    return tpp_link_conn_wake(&r.conn);
  }
};

TEST_F(Wake, AWakeBeforeTheWaitIsKept) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  wake_cases::BeforeTheWait([&](std::uint64_t t) { return Wait(r, t); },
                            [&] { return Wakes(r); });
}

TEST_F(Wake, AWakeFromAnotherThreadEndsTheWaitThatSleeps) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  wake_cases::DuringTheWait([&](std::uint64_t t) { return Wait(r, t); },
                            [&] { return Wakes(r); });
}

TEST_F(Wake, OneWakeEndsOneWait) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  wake_cases::OneWakeEndsOneWait([&](std::uint64_t t) { return Wait(r, t); },
                                 [&] { return Wakes(r); });
}

TEST_F(Wake, NoWakeIsLostBetweenTheLookAndTheWait) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  wake_cases::NoWakeIsLost([&](std::uint64_t t) { return Wait(r, t); },
                           [&] { return Wakes(r); });
}

TEST_F(Wake, TheWakeIsTheSameOverUseAndOverConnect) {
  Rig r({.use = true});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  ASSERT_NE(r.conn.hooks, nullptr);
  EXPECT_NE(r.conn.hooks->wake, nullptr);
  wake_cases::BeforeTheWait([&](std::uint64_t t) { return Wait(r, t); },
                            [&] { return Wakes(r); });
}

TEST_F(Wake, APostAndAWakeThatBothComeBeforeTheWaitEndOneWait) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive();  // the stack posts: CONNECTED, the MTU, the subscription
  EXPECT_EQ(Wakes(r), TPP_LINK_OK);
  EXPECT_FALSE(r.Events().empty());  // the application loop reads what the stack posted
  {
    const std::uint64_t ms = Took([&] {
      EXPECT_EQ(Wait(r, tpp_os_now_ms() + 5000), TPP_LINK_OK);
    });  // the signal still holds them, as one
    EXPECT_LT(ms, 500U);
  }
  {
    const std::uint64_t ms =
        Took([&] { EXPECT_EQ(Wait(r, tpp_os_now_ms() + 150), TPP_LINK_OK); });
    EXPECT_GE(ms, 140U);
  }
}

TEST_F(Wake, ANullAnEmptyAndAClosedConnAreAnswered) {
  Rig r;
  EXPECT_EQ(tpp_link_conn_wake(nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(Wakes(r), TPP_LINK_E_INVALID_ARGUMENT);  // not opened yet: the conn is empty
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  tpp_link_conn_close(&r.conn);
  EXPECT_EQ(Wakes(r), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
