// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/close_test.cc Closing a conn: connect owns the stack
 * (the CLOSE is offered once, then the stack is stopped), use only lends it (nothing
 * stopped, the connection stays). @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/duo.h"

namespace {

using bttest::Duo;

/// The tests of closing the binding, with a helper that finds an entry in the log of the
/// fake stack.
class Close : public bttest::BtTest {
 protected:
  // The index of the first entry of the log that starts with what, -1 when there is none.
  int Find(const std::string& what) {
    for (std::size_t i = 0; i < fake.log.size(); i++) {
      if (fake.log[i].rfind(what, 0) == 0) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }
};

TEST_F(Close, ConnectOffersTheCloseOnceAndThenStopsTheStackAndUnbinds) {
  Duo d(fake);
  ASSERT_EQ(d.Open(), TPP_LINK_OK);
  ASSERT_TRUE(d.Arrive());
  d.Settle();
  fake.Hold(true);  // the report of the CLOSE never comes: the stack is stopped under it
  const int before = fake.notifies;
  tpp_link_conn_close(&d.rig.conn);
  EXPECT_EQ(fake.notifies, before + 1);  // the CLOSE, once
  EXPECT_EQ(fake.stops, 1);
  EXPECT_EQ(fake.unbinds, 1);
  EXPECT_FALSE(fake.running);
  EXPECT_GT(Find("stop"), Find("notify"));
  EXPECT_EQ(fake.violations, 0);
}

TEST_F(Close, UseOffersTheCloseOnceAndNeverStopsOrDisconnects) {
  Duo d(fake, {.use = true});
  ASSERT_EQ(d.Open(), TPP_LINK_OK);
  ASSERT_TRUE(d.Arrive());
  d.Settle();
  const int before = fake.notifies;
  tpp_link_conn_close(&d.rig.conn);
  EXPECT_EQ(fake.notifies, before + 1);
  EXPECT_EQ(fake.stops, 0);
  EXPECT_EQ(fake.disconnects, 0);
  EXPECT_EQ(fake.unbinds, 1);
  EXPECT_TRUE(fake.registered);
  EXPECT_TRUE(
      fake.connected);  // the central stays connected: the stack is the application's
  EXPECT_EQ(fake.violations, 0);
}

TEST_F(Close, AStackThatUseLetGoCanBeUsedAgainAndConnectCanStartItAgain) {
  {
    Duo d(fake, {.use = true});
    ASSERT_EQ(d.Open(), TPP_LINK_OK);
    tpp_link_conn_close(&d.rig.conn);
    EXPECT_EQ(d.Open(), TPP_LINK_OK);  // the same stack, bound again
  }
  EXPECT_EQ(fake.binds, 2);
  EXPECT_EQ(fake.unbinds, 2);
  Duo c(fake);
  ASSERT_EQ(c.Open(), TPP_LINK_OK);  // connect registers (the same table) and starts
  EXPECT_EQ(fake.starts, 1);
  EXPECT_EQ(fake.table_changes, 1);
}

TEST_F(Close, ACloseWithNoSessionOffersNothingAndStillLetsGoOfTheStack) {
  Duo d(fake);
  ASSERT_EQ(d.Open(), TPP_LINK_OK);  // nobody connected
  tpp_link_conn_close(&d.rig.conn);
  EXPECT_EQ(fake.notifies, 0);
  EXPECT_EQ(fake.stops, 1);
  EXPECT_EQ(fake.unbinds, 1);
}

TEST_F(Close, ARecordThatTheStackPostsAfterTheCloseFindsNoBinding) {
  Duo d(fake);
  ASSERT_EQ(d.Open(), TPP_LINK_OK);
  ASSERT_TRUE(d.Arrive());
  tpp_link_conn_close(&d.rig.conn);
  fake.Connect();  // the task of a stack that is stopped posts nothing, and one that is
                   // not would find the sink unbound
  fake.Subscribe(true);
  fake.Flush();
  EXPECT_EQ(fake.violations, 0);
  EXPECT_EQ(fake.refused_posts, 0);
}

}  // namespace
