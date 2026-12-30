// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/broker_limits_test.cc The MQTT driver against a real
 * broker that limits or refuses: Receive Maximum 2, a small Maximum Packet Size, one too
 * small to carry a unit, a refused subscription, Maximum QoS 0, no wildcards.
 * @ingroup link_mqtt */
#include "link/drivers/mqtt/broker/mqtt_env.hpp"

namespace {

using namespace mqtt_test;

/// n bytes of a pattern that starts at seed.
Bytes Pattern(std::size_t n, std::uint8_t seed) {
  Bytes v(n);
  for (std::size_t i = 0; i < n; i++) {
    v[i] = static_cast<std::uint8_t>(seed + i * 7);
  }
  return v;
}

TEST_F(Mq, ReceiveMaximumTwoHoldsTheInFlightPlacesAndLosesNothing) {
  ASSERT_TRUE(StartBroker({"-receive-max", "2"}));
  Device d(Addr(port), "dev-r2", {}, 1);
  Host h(Addr(port), "host-r2", {"dev-r2"}, {});
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-r2");
  auto step = [&] {
    d.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 8000));
  EXPECT_EQ(d.net.n_limit, 2u);  // the least of the 16 asked and the 2 of the broker
  EXPECT_EQ(h.net.n_limit, 2u);
  constexpr int kN = 60;
  int sent = 0;
  ASSERT_TRUE(Until(
      step,
      [&] {
        while (sent < kN &&
               d.app.Publish(Pattern(40, static_cast<std::uint8_t>(sent)), false) == 0) {
          sent++;
        }
        return p->app.messages.size() == static_cast<std::size_t>(kN);
      },
      20000));
  for (int i = 0; i < kN; i++) {
    EXPECT_EQ(p->app.messages[static_cast<std::size_t>(i)],
              Pattern(40, static_cast<std::uint8_t>(i)))
        << i;  // in order, none lost
  }
  EXPECT_EQ(d.net.stats.puback_failed, 0u);
}

TEST_F(Mq, ASmallMaximumPacketSizeShrinksTheUnitAndLongMessagesAreFragmented) {
  ASSERT_TRUE(StartBroker({"-max-packet", "200"}));
  Device d(Addr(port), "dev-mp", {}, 1);
  Host h(Addr(port), "host-mp", {"dev-mp"}, {});
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-mp");
  auto step = [&] {
    d.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 8000));
  EXPECT_LT(d.link.unit, 200u);
  EXPECT_GE(d.link.unit, 20u);
  const Bytes big = Pattern(1500, 4);
  ASSERT_EQ(d.app.Call(big), 0);
  ASSERT_TRUE(Until(step, [&] { return !d.app.call_status.empty(); }, 20000));
  EXPECT_EQ(d.app.call_status[0], 0u);
  EXPECT_EQ(d.app.answers[0], big);
}

TEST_F(Mq, AMaximumPacketSizeThatLeavesNoRoomNeverBringsTheTransportUp) {
  ASSERT_TRUE(StartBroker({"-max-packet", "40"}));
  Device d(Addr(port), "dev-tiny", {}, 1);
  ASSERT_EQ(d.Start(), 0);
  Until([&] { d.Step(); }, [] { return false; }, 700);
  EXPECT_FALSE(d.app.Open());
  EXPECT_FALSE(d.link.up);
  EXPECT_GE(d.net.stats.connects, 1u);  // it tried, it was told (0x95) and it tries again
  EXPECT_GE(d.net.stats.unit_down, 1u);
}

TEST_F(Mq, ARefusedSubscriptionKeepsTheTransportDown) {
  ASSERT_TRUE(StartBroker({"-deny-sub", "dev-no"}));
  Device d(Addr(port), "dev-no", {}, 1);
  Device ok(Addr(port), "dev-yes", {}, 2);
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(ok.Start(), 0);
  ASSERT_TRUE(Until(
      [&] {
        d.Step();
        ok.Step();
      },
      [&] { return ok.link.up != 0u && d.net.stats.last_suback != 0; }, 8000));
  EXPECT_EQ(d.net.stats.last_suback, 0x87u);
  EXPECT_FALSE(d.link.up);
}

TEST_F(Mq, MaximumQosZeroIsRefused) {
  ASSERT_TRUE(StartBroker({"-max-qos", "0"}));
  Device d(Addr(port), "dev-q0", {}, 1);
  ASSERT_EQ(d.Start(), 0);
  Until([&] { d.Step(); }, [] { return false; }, 500);
  EXPECT_FALSE(d.link.up);
  EXPECT_EQ(d.net.stats.connects, 0u);  // never up
}

TEST_F(Mq, AHostThatNeedsTheWildcardStopsWhenTheBrokerHasNone) {
  ASSERT_TRUE(StartBroker({"-no-wildcard"}));
  Host h(Addr(port), "host-nw", {}, {});
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-nw");
  ASSERT_NE(p, nullptr);
  Until([&] { h.Step(); }, [&] { return h.net.stats.stopped != 0; }, 5000);
  EXPECT_EQ(h.net.stats.stopped, 0xA2u);
  EXPECT_FALSE(p->link.up);
}

}  // namespace
