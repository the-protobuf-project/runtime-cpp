// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/transport/tests/transport_test.cpp transport_test.cpp: USB or Bluetooth
 * on the simulated chip: the first choice, a new one after a restart and after a power
 * loss, one that cannot start, a flash that refuses or is damaged, and the crash loop.
 * Two wires in memory stand for the two transports; the real drivers are opened only by
 * the entry of a board. @ingroup fw_transport */
#include <optional>

#include "crash_rig.hpp"
#include "rig.hpp"
#include "tpp/firmware/app/app.h"
#include "tpp/hw_sim_store.hpp"
#include "transport_test_rig.hpp"

namespace {
TEST(Transport, TheIniFileHoldsUntilSomebodyChooses) {
  for (const Transport first : {Transport::Wire, Transport::Bluetooth}) {
    sim::reset();
    Device d(first);
    ASSERT_TRUE(d.Start());
    EXPECT_EQ(d.choice.used(), first);
    EXPECT_EQ(OnBluetooth(), first == Transport::Bluetooth);
    EXPECT_FALSE(d.choice.fell_back());
    EXPECT_EQ(d.wire_opens + d.radio_opens, 1);  // exactly one is opened
    EXPECT_TRUE(d.Reached(first));
    EXPECT_FALSE(sim::store_has(tpp::fw::kKeyTransport));  // nothing is written by itself
  }
}

TEST(Transport, AHostChoosesAndTheNextStartFollowsAlsoAfterAPowerLoss) {
  sim::reset();
  {
    Device d(Transport::Wire);
    ASSERT_TRUE(d.Start() && d.Reached(Transport::Wire) && d.Ask(true));
    EXPECT_FALSE(d.host.answer.on);  // the link that carried the question stays as it is
    EXPECT_FALSE(OnBluetooth());
    EXPECT_TRUE(d.runner.restart(d.now).ok());
  }
  sim::warm_restart();
  {
    Device d(Transport::Wire);
    ASSERT_TRUE(d.Start());
    EXPECT_EQ(d.wire_opens, 0);
    ASSERT_TRUE(d.Reached(Transport::Bluetooth));
  }
  sim::power_loss();
  {
    Device d(Transport::Wire);
    ASSERT_TRUE(d.Start() && d.Reached(Transport::Bluetooth) && d.Ask(false));
    EXPECT_TRUE(d.host.answer.on);
  }
  sim::power_loss();
  Device d(Transport::Bluetooth);  // a newer ini file does not undo what the owner chose
  ASSERT_TRUE(d.Start());
  EXPECT_TRUE(d.Reached(Transport::Wire));
}

TEST(Transport, OneThatCannotStartGivesWayToTheOther) {
  for (const Transport chosen : {Transport::Wire, Transport::Bluetooth}) {
    const Transport other =
        chosen == Transport::Wire ? Transport::Bluetooth : Transport::Wire;
    sim::reset();
    Device d(chosen);
    ASSERT_TRUE(d.Start(chosen != Transport::Wire, chosen != Transport::Bluetooth));
    EXPECT_EQ(d.choice.used(), other);
    EXPECT_TRUE(d.choice.fell_back());
    EXPECT_EQ(OnBluetooth(), other == Transport::Bluetooth);
    EXPECT_EQ(d.choice.wanted(), chosen);  // the next start tries it again
    EXPECT_TRUE(d.Reached(other));
  }
  sim::reset();
  Device none(Transport::Wire);
  EXPECT_FALSE(none.Start(false, false));
  EXPECT_EQ(none.wire_opens + none.radio_opens, 2);  // each once
}

TEST(Transport, TheCrashLoopTakesTheWire) {
  sim::reset();
  ASSERT_TRUE(TransportChoice(Transport::Wire).want(Transport::Bluetooth).ok());
  for (std::uint32_t i = 0; i < tpp::fw::kCrashLimit; ++i) {
    Device d(Transport::Wire);
    ASSERT_TRUE(d.Start());
    EXPECT_EQ(d.choice.used(), Transport::Bluetooth) << i;
    sim::crash();
    sim::warm_restart();
  }
  Device d(Transport::Wire);
  ASSERT_TRUE(d.Start());
  EXPECT_EQ(d.runner.life(), tpp::fw::Life::Safe);
  EXPECT_EQ(d.choice.used(), Transport::Wire);
  EXPECT_EQ(d.radio_opens, 0);
}

TEST(Transport, AFlashThatRefusesOrIsDamagedLeavesADeviceThatStarts) {
  sim::reset();
  {
    TransportChoice c(Transport::Wire);
    sim::store_refuse(TPP_LINK_E_IO);
    EXPECT_FALSE(UseBluetooth(true).ok());
    EXPECT_EQ(c.wanted(), Transport::Wire);
    sim::store_refuse(0);
    ASSERT_TRUE(UseBluetooth(true).ok());
    EXPECT_EQ(c.wanted(), Transport::Bluetooth);
  }
  ASSERT_TRUE(sim::store_damage(tpp::fw::kKeyTransport, 3));
  EXPECT_EQ(Wanted(), Transport::Wire);
  tpp::fw::Store store;
  ASSERT_TRUE(
      store.save_u32(tpp::fw::kKeyTransport, 7).ok());  // a number of a newer firmware
  EXPECT_EQ(Wanted(), Transport::Wire);
}

TEST(Transport, AFirmwareWithOneOfThemRefusesToChoose) {
  sim::reset();
  EXPECT_EQ(UseBluetooth(true).value(), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_fw_use_bluetooth(true), TPP_LINK_E_UNSUPPORTED);
  EXPECT_FALSE(tpp_fw_on_bluetooth());
  EXPECT_FALSE(sim::store_has(tpp::fw::kKeyTransport));
  const TransportChoice c(Transport::Bluetooth);
  EXPECT_TRUE(tpp_fw_on_bluetooth());
  EXPECT_EQ(tpp_fw_use_bluetooth(false), TPP_LINK_OK);
  EXPECT_EQ(Wanted(), Transport::Wire);
}

}  // namespace
