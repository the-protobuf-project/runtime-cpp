// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/broker_load_test.cc Ten thousand acknowledged publishes
 * from a device to a host through a real broker on 127.0.0.1 while the device's leg is
 * cut again and again: how many were acknowledged, how many ended UNAVAILABLE, how many
 * reached the host twice, how many that were acknowledged never arrived.
 * @ingroup link_mqtt */
#include <set>

#include "link/drivers/mqtt/broker/mqtt_env.hpp"

namespace {

using namespace mqtt_test;

constexpr std::uint32_t kTotal = 10000, kCutEvery = 350;

TEST_F(Mq, TenThousandAcknowledgedMessagesWithCutLegs) {
  ASSERT_TRUE(StartBroker());
  Relay relay(port);
  Device d(Addr(relay.port), "dev-load", {}, 1);
  Host h(Addr(port), "host-load", {"dev-load"}, {});
  ASSERT_EQ(d.Start(), 0);
  ASSERT_EQ(h.Start(), 0);
  Peer* p = h.Link("dev-load");
  auto step = [&] {
    d.Step();
    h.Step();
  };
  ASSERT_TRUE(Until(step, [&] { return d.app.Open() && p->app.Open(); }, 8000));
  std::uint32_t next = 0, issued_ok = 0, cuts = 0;
  std::vector<std::uint32_t>
      id_of;  // the number of each publish, in the order of the results
  auto payload = [](std::uint32_t n) {
    Bytes b(24, 0xA5);
    for (int i = 0; i < 4; i++) {
      b[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(n >> (8 * i));
    }
    return b;
  };
  const std::uint64_t end = tpp_os_now_ms() + 240000;
  while (tpp_os_now_ms() < end &&
         !(next == kTotal && d.app.pub_status.size() == kTotal)) {
    step();
    if (next < kTotal && d.app.Open() && d.app.Publish(payload(next), true) == 0) {
      id_of.push_back(next++);
      if (next % kCutEvery == 0) {
        relay.Cut();
        cuts++;
      }
    }
    usleep(50);
  }
  Until(step, [&] { return false; }, 1500);  // what is still on its way
  ASSERT_EQ(d.app.pub_status.size(), static_cast<std::size_t>(kTotal))
      << "publishes still waiting for their result";
  std::set<std::uint32_t> seen;
  std::uint32_t duplicates = 0;
  for (const Bytes& m : p->app.messages) {
    std::uint32_t n = 0;
    for (int i = 0; i < 4; i++) {
      n |= static_cast<std::uint32_t>(m[static_cast<std::size_t>(i)]) << (8 * i);
    }
    if (!seen.insert(n).second) {
      duplicates++;
    }
  }
  std::uint32_t ok = 0, unavailable = 0, lost = 0;
  for (std::size_t i = 0; i < d.app.pub_status.size(); i++) {
    const std::uint32_t st = d.app.pub_status[i];
    if (st == 0) {
      ok++;
      if (seen.count(id_of[i]) == 0) {
        lost++;
      }
    } else {
      unavailable++;
    }
  }
  (void)issued_ok;
  std::printf(
      "TEN THOUSAND: ok %u unavailable %u duplicates %u lost %u (cuts %u, connections of "
      "the device %u)\n",
      ok, unavailable, duplicates, lost, cuts, d.net.stats.connects);
  EXPECT_EQ(ok + unavailable, kTotal);
  EXPECT_EQ(lost, 0u);
  EXPECT_GE(d.net.stats.connects, 2u);
}

}  // namespace
