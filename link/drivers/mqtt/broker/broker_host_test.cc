// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/broker_host_test.cc One host with several devices
 * through a real broker on 127.0.0.1: a list of three, and a host without a list that
 * starts a link for each device it hears. @ingroup link_mqtt */
#include "link/drivers/mqtt/broker/mqtt_env.hpp"

namespace {

using namespace mqtt_test;

/// n bytes of who, so each sender's payload can be told apart.
Bytes Tag(std::uint8_t who, std::size_t n) {
  return Bytes(n, who);
}

TEST_F(Mq, OneHostThreeDevicesEachWithItsOwnSession) {
  ASSERT_TRUE(StartBroker());
  const char* ids[] = {"dev-a", "dev-b", "dev-c"};
  std::vector<std::unique_ptr<Device>> devs;
  for (std::uint32_t i = 0; i < 3; i++) {
    devs.push_back(std::make_unique<Device>(Addr(port), ids[i], Settings{}, i + 1));
  }
  Host h(Addr(port), "host-3", {ids[0], ids[1], ids[2]}, {});
  ASSERT_EQ(h.Start(), 0);
  std::vector<Peer*> ps;
  for (const char* id : ids) {
    ps.push_back(h.Link(id));
  }
  for (Peer* p : ps) {
    ASSERT_NE(p, nullptr);
  }
  for (auto& d : devs) {
    ASSERT_EQ(d->Start(), 0);
  }
  auto step = [&] {
    for (auto& d : devs) {
      d->Step();
    }
    h.Step();
  };
  ASSERT_TRUE(Until(
      step,
      [&] {
        return devs[0]->app.Open() && devs[1]->app.Open() && devs[2]->app.Open() &&
               ps[0]->app.Open() && ps[1]->app.Open() && ps[2]->app.Open();
      },
      10000));
  for (std::uint8_t i = 0; i < 3; i++) {
    ASSERT_EQ(devs[i]->app.Publish(Tag(static_cast<std::uint8_t>(i + 1), 20u + i), true),
              0);
    ASSERT_EQ(ps[i]->app.Publish(Tag(static_cast<std::uint8_t>(i + 11), 30u + i), true),
              0);
  }
  ASSERT_TRUE(Until(
      step,
      [&] {
        for (std::size_t i = 0; i < 3; i++) {
          if (devs[i]->app.messages.empty() || ps[i]->app.messages.empty()) {
            return false;
          }
        }
        return true;
      },
      10000));
  for (std::uint8_t i = 0; i < 3;
       i++) {  // each message reached the right end and no other
    EXPECT_EQ(ps[i]->app.messages,
              (std::vector<Bytes>{Tag(static_cast<std::uint8_t>(i + 1), 20u + i)}));
    EXPECT_EQ(devs[i]->app.messages,
              (std::vector<Bytes>{Tag(static_cast<std::uint8_t>(i + 11), 30u + i)}));
  }
  ASSERT_TRUE(Until(
      step,
      [&] {
        return devs[0]->app.pub_status.size() + devs[1]->app.pub_status.size() +
                       devs[2]->app.pub_status.size() ==
                   3 &&
               ps[0]->app.pub_status.size() + ps[1]->app.pub_status.size() +
                       ps[2]->app.pub_status.size() ==
                   3;
      },
      10000));
  for (auto& d : devs) {
    ASSERT_EQ(d->app.Call(Tag(5, 40)), 0);
  }
  ASSERT_TRUE(Until(
      step,
      [&] {
        return devs[0]->app.call_status.size() + devs[1]->app.call_status.size() +
                   devs[2]->app.call_status.size() ==
               3;
      },
      10000));
  for (auto& d : devs) {
    EXPECT_EQ(d->app.answers[0], Tag(5, 40));
  }
  EXPECT_EQ(h.net.stats.connects, 1u);  // one connection of the host serves them all
  EXPECT_EQ(h.net.stats.ignored, 0u);
}

TEST_F(Mq, AHostWithoutAListStartsALinkForEachDeviceItHears) {
  ASSERT_TRUE(StartBroker());
  Host h(Addr(port), "host-w", {}, {});
  ASSERT_EQ(h.Start(), 0);
  Device d1(Addr(port), "dev-1", {}, 1), d2(Addr(port), "dev-2", {}, 2);
  ASSERT_EQ(d1.Start(), 0);
  ASSERT_EQ(d2.Start(), 0);
  auto step = [&] {
    d1.Step();
    d2.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(
      step,
      [&] {
        return h.peers.size() == 2 && h.peers[0]->app.Open() && h.peers[1]->app.Open() &&
               d1.app.Open() && d2.app.Open();
      },
      15000));
  EXPECT_EQ(h.heard.size(), 2u);
  ASSERT_EQ(d1.app.Call(Tag(9, 33)), 0);
  ASSERT_TRUE(Until(step, [&] { return !d1.app.call_status.empty(); }, 10000));
  EXPECT_EQ(d1.app.answers[0], Tag(9, 33));
}

}  // namespace
