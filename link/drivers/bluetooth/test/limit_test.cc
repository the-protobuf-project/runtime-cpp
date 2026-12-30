// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/limit_test.cc A port that carries less than the
 * binding's default: the build of the binding with TPP_BT_PORT_MAX_UNIT=100 (the port's
 * own limit, port.h). @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/rig.h"

namespace {

using bttest::Rig;
using bttest::Unit;

/// The tests of the unit limit of the port.
class Limit : public bttest::BtTest {};

TEST_F(Limit, TheLimitOfThePortBoundsTheUnitSizeWhateverTheOptionsAskFor) {
  static_assert(TPP_BT_PORT_MAX_UNIT == 100U,
                "this test is built with a port that carries 100");
  for (const std::uint32_t asked : {0U, 244U, 514U}) {
    fake.Reset();
    Rig r({.max_unit = asked});
    ASSERT_EQ(r.Open(), TPP_LINK_OK);
    EXPECT_EQ(r.conn.ops.mtu, 100U);
    EXPECT_EQ(fake.preferred_unit, 100U);  // the ATT MTU offered is 103
    Arrive(517);
    EXPECT_EQ(r.Events(), "UP:100");
  }
}

TEST_F(Limit, AnAskBelowTheLimitStandsAndAConfigMtuAboveItIsUnsupported) {
  Rig r({.max_unit = 60});
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  EXPECT_EQ(r.conn.ops.mtu, 60U);
  Rig wide({.config_mtu = 101});
  EXPECT_EQ(wide.Open(), TPP_LINK_E_UNSUPPORTED);
}

TEST_F(Limit, AWriteUpToTheLimitReachesLinkAndOneBeyondEndsTheConnection) {
  Rig r;
  ASSERT_EQ(r.Open(), TPP_LINK_OK);
  Arrive(517);
  ASSERT_EQ(r.Events(), "UP:100");
  fake.Write(Unit(100, 3));
  fake.Write(Unit(101, 4));
  fake.Flush();
  ASSERT_EQ(r.Units().size(), 1U);
  EXPECT_EQ(r.Events(), "DOWN");
}

}  // namespace
