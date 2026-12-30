// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/unit_status_test.cc A unit size that the link refuses is never
 * ignored silently (link#22, decided by the lead): an UP or UNIT event with a unit above
 * Limits::mtu, or 0, is InvalidArgument as base.hpp says and as tpp_link_conn_step
 * answers in C. The pump has no result to carry it, so Connection::status() says it
 * (LinkBase::unit_status), and the link stays down: no HELLO goes out (the nonce source
 * is asked before the unit is checked, as it always was). The next unit that the link
 * takes clears it. Over the scripted driver of cpp_script.h with a fake that gives the
 * events. @ingroup link_conn */
#include "gtest/gtest.h"
#include "link/drivers/conn/cpp_script.h"

namespace {

using namespace events_cpp;  // NOLINT: the names of the scripted driver
using tpp::link::State;
using tpp::link::Status;

constexpr std::uint32_t kAbove = 245;  ///< One byte above kLimits.mtu (244).

TEST(UnitStatus, AnUpAboveTheLimitIsInvalidArgumentAndTheLinkStaysDown) {
  Device rig(0, &kBoth);
  EXPECT_EQ(rig.conn.status(), Status::Ok);
  rig.script.Event(TPP_LINK_CONN_UP, kAbove);
  rig.conn.pump(10);
  EXPECT_EQ(rig.conn.status(), Status::InvalidArgument);
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_TRUE(rig.script.sent.empty());  // no HELLO
  rig.conn.pump(20);  // the UP was consumed: nothing happens by itself, and the status
                      // stays until a unit is taken
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_EQ(rig.conn.status(), Status::InvalidArgument);
}

TEST(UnitStatus, TheLimitItselfIsTakenAndClearsTheStatus) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, kAbove);
  rig.conn.pump(10);
  ASSERT_EQ(rig.conn.status(), Status::InvalidArgument);
  rig.script.Event(TPP_LINK_CONN_UP, kLimits.mtu);  // the next UP, with a unit that fits
  rig.conn.pump(20);
  EXPECT_EQ(rig.conn.status(), Status::Ok);
  EXPECT_TRUE(rig.State() == State::Hello);
  EXPECT_EQ(rig.Mtu(), kLimits.mtu);
  EXPECT_EQ(rig.script.sent.size(),
            1U);  // the HELLO of the UP that fits, none for the other
}

TEST(UnitStatus, AnUpWithNoUnitSizeIsInvalidArgument) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 0);
  rig.conn.pump(10);
  EXPECT_EQ(rig.conn.status(), Status::InvalidArgument);
  EXPECT_TRUE(rig.State() == State::Closed);
  EXPECT_EQ(g_source[0].calls, 0U);
}

TEST(UnitStatus, AUnitEventAboveTheLimitDoesNotChangeTheUnitOfAnOpenLink) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, 100);
  rig.conn.pump(10);
  ASSERT_TRUE(rig.State() == State::Hello);
  rig.script.Event(TPP_LINK_CONN_UNIT, 1000);
  rig.conn.pump(20);
  EXPECT_EQ(rig.conn.status(), Status::InvalidArgument);
  EXPECT_EQ(rig.Mtu(), 100U);                // the size it had
  EXPECT_TRUE(rig.State() == State::Hello);  // the session goes on
  rig.script.Event(TPP_LINK_CONN_UNIT, 150);
  rig.conn.pump(30);
  EXPECT_EQ(rig.conn.status(), Status::Ok);
  EXPECT_EQ(rig.Mtu(), 150U);
}

TEST(UnitStatus, AClosedConnectionIsBadStateWhateverTheUnit) {
  Device rig(0, &kBoth);
  rig.script.Event(TPP_LINK_CONN_UP, kAbove);
  rig.conn.pump(10);
  rig.conn.close();
  EXPECT_EQ(rig.conn.status(), Status::BadState);
}

}  // namespace
