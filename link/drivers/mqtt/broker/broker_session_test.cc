// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/broker_session_test.cc The MQTT driver against a real
 * broker on 127.0.0.1: a session with publish, call and streams both ways, a cut leg, a
 * restarted broker, a takeover. See mqtt_env.hpp. @ingroup link_mqtt */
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

TEST_F(Mq, PublishCallAndStreamsBothWays) {
  ASSERT_TRUE(StartBroker());
  Device d(Addr(port), "dev-001", {}, 1);
  Host h(Addr(port), "host-1", {"dev-001"}, {});
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-001");
  ASSERT_NE(p, nullptr);
  auto step = [&] {
    d.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 8000));
  ASSERT_EQ(d.app.Publish(Pattern(30, 1), true), 0);
  ASSERT_EQ(p->app.Publish(Pattern(40, 2), true), 0);
  ASSERT_TRUE(Until(
      step,
      [&] {
        return !p->app.messages.empty() && !d.app.messages.empty() &&
               d.app.pub_status.size() == 1 && p->app.pub_status.size() == 1;
      },
      8000));
  EXPECT_EQ(p->app.messages[0], Pattern(30, 1));
  EXPECT_EQ(d.app.messages[0], Pattern(40, 2));
  EXPECT_EQ(d.app.pub_status[0], 0u);
  const Bytes big = Pattern(
      2500,
      9);  // above the unit: fragmented, with progress ACKs (the binding is not RELIABLE)
  ASSERT_EQ(d.app.Call(big), 0);
  ASSERT_EQ(p->app.Call(big, 33, 2), 0);  // both at once, on two channels
  ASSERT_TRUE(Until(
      step, [&] { return !d.app.call_status.empty() && !p->app.call_status.empty(); },
      15000));
  EXPECT_EQ(d.app.call_status[0], 0u);
  EXPECT_EQ(d.app.answers[0], big);
  EXPECT_EQ(p->app.call_status[0], 0u);
  EXPECT_EQ(p->app.answers[0], big);
  Until(step, [] { return false; }, 100);
  ASSERT_EQ(
      d.app.Call({}, 34),
      0);  // a stream of ten items from the host to the device, and one the other way
  ASSERT_EQ(p->app.Call({}, 34, 2), 0);
  ASSERT_TRUE(Until(
      step,
      [&] { return d.app.call_status.size() == 2 && p->app.call_status.size() == 2; },
      15000));
  EXPECT_EQ(d.app.items.size(), 10u);
  EXPECT_EQ(p->app.items.size(), 10u);
  EXPECT_EQ(d.app.call_status[1], 0u);
  EXPECT_EQ(d.net.stats.connects, 1u);
  EXPECT_EQ(d.net.stats.ignored, 0u);
}

TEST_F(Mq, ACutLegIsUnavailableAndTheOldSessionDoesNotLeak) {
  ASSERT_TRUE(StartBroker());
  Relay relay(port);
  Device d(Addr(relay.port), "dev-002", {}, 1);
  Host h(Addr(port), "host-2", {"dev-002"}, {});
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-002");
  auto step = [&] {
    d.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 8000));
  ASSERT_EQ(d.app.Call(Pattern(50, 3)),
            0);  // in flight: the host is not stepped, so no reply comes
  const std::uint32_t handled = p->app.handled;
  Until([&] { d.Step(); }, [] { return false; }, 100);
  relay.Cut();
  ASSERT_TRUE(Until([&] { d.Step(); }, [&] { return !d.app.call_status.empty(); }, 5000));
  EXPECT_EQ(d.app.call_status[0],
            static_cast<std::uint32_t>(TPP_LINK_STATUS_UNAVAILABLE));
  EXPECT_FALSE(d.app.events.empty());
  ASSERT_TRUE(Until(
      step, [&] { return d.app.Open() && p->app.Open() && d.net.stats.connects == 2; },
      10000));                              // a new connection, a new session
  EXPECT_LE(p->app.handled - handled, 1u);  // the handler ran at most once for the call
  const std::size_t before = p->app.messages.size();
  ASSERT_EQ(d.app.Publish(Pattern(20, 5), true), 0);
  ASSERT_TRUE(Until(step, [&] { return p->app.messages.size() > before; }, 8000));
  Until(step, [] { return false; }, 300);
  EXPECT_EQ(p->app.messages.size(),
            before + 1);  // nothing of the old session arrived on the new connection
  EXPECT_GE(d.net.stats.downs, 1u);
}

TEST_F(Mq, TheBrokerKilledAndStartedAgain) {
  ASSERT_TRUE(StartBroker());
  Device d(Addr(port), "dev-003", {}, 1);
  Host h(Addr(port), "host-3", {"dev-003"}, {});
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-003");
  auto step = [&] {
    d.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 8000));
  broker.Kill();
  ASSERT_TRUE(Until(
      step, [&] { return d.net.stats.downs == 1 && h.net.stats.downs == 1; }, 8000));
  EXPECT_FALSE(d.app.Open());
  Until(step, [] { return false; }, 300);  // attempts fail while the broker is away
  ASSERT_TRUE(StartBroker());
  ASSERT_TRUE(Until(
      step, [&] { return d.app.Open() && p->app.Open() && d.net.stats.connects == 2; },
      15000));
  ASSERT_EQ(p->app.Publish(Pattern(10, 4), true), 0);
  ASSERT_TRUE(Until(step, [&] { return !d.app.messages.empty(); }, 8000));
}

TEST_F(Mq, ATakeoverEndsForGood) {
  ASSERT_TRUE(StartBroker());
  Device first(Addr(port), "dev-004", {}, 1);
  ASSERT_EQ(first.Start(), 0);
  ASSERT_TRUE(
      Until([&] { first.Step(); }, [&] { return first.net.stats.connects == 1; }, 8000));
  Device second(
      Addr(port), "dev-004", {},
      2);  // the same client identifier: the broker disconnects the first with 0x8E
  ASSERT_EQ(second.Start(), 0);
  ASSERT_TRUE(Until(
      [&] {
        first.Step();
        second.Step();
      },
      [&] { return first.net.stats.stopped == 0x8E; }, 8000));
  Until(
      [&] {
        first.Step();
        second.Step();
      },
      [] { return false; }, 600);
  EXPECT_EQ(first.net.stats.connects, 1u);  // it does not reconnect of its own accord
  EXPECT_EQ(second.net.stats.connects, 1u);
  EXPECT_EQ(second.net.stats.downs, 0u);
}

}  // namespace
