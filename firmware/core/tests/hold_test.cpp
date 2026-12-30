// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/tests/hold_test.cpp hold_test.cpp: max_hold_ms on the device: an
 * output that is away from its safe level goes there when the application does not write
 * it for that long. For each kind of part, by C++ and by C, with a full alarm table, with
 * and without a link, in every life state, and for a Glow, whose frames are no write.
 * @ingroup fw_core */
#include "gtest/gtest.h"
#include "tpp/firmware.hpp"
#include "tpp/firmware/app/app_c.hpp"
#include "tpp/hw_sim.hpp"
#include "tpp/hw_sim_analog.hpp"

using namespace tpp::fw;

namespace {
constexpr Wire kWires[] = {{"relay", 3, Role::Output, Active::High, 0, false, 500},
                           {"dimmer", 10, Role::Output, Active::High, 0, true, 500},
                           {"rgb", 48, Role::Output, Active::High, 0, true, 500},
                           {"free", 4, Role::Output, Active::High, 0, false}};
/// The four parts on a runner with no link.
struct Desk {
  std::uint64_t now = 1000;  ///< The clock.
  Runner runner;             ///< The runner.
  Led relay{kWires[0]};      ///< A plain output.
  Dimmer dimmer{kWires[1]};  ///< A PWM output.
  RgbLed rgb{kWires[2]};     ///< An addressable LED.
  Led free_led{kWires[3]};   ///< An output with no hold time.
  Glow glow{rgb};            ///< Smooth colours.
  /// Wires and starts, unless the test wants to do that itself.
  explicit Desk(bool start = true) {
    sim::reset();
    EXPECT_TRUE(runner.wire(kWires).ok());
    for (Part* p : {static_cast<Part*>(&relay), static_cast<Part*>(&dimmer),
                    static_cast<Part*>(&rgb), static_cast<Part*>(&free_led)}) {
      EXPECT_TRUE(runner.add(*p).ok());
    }
    if (start) {
      EXPECT_TRUE(runner.start(now).ok());
    }
  }
  /// A round at each millisecond.
  void Run(std::uint32_t ms) {
    for (const std::uint64_t end = now + ms; now < end;) {
      runner.run_due(++now);
    }
  }
  /// Switches everything on.
  void On() {
    EXPECT_EQ(relay.set(true), 0);
    EXPECT_EQ(dimmer.set(700), 0);
    EXPECT_EQ(rgb.show({40, 0, 0}), 0);
    EXPECT_EQ(free_led.set(true), 0);
  }
  /// How many of the three with a hold time are on.
  int Lit() const {
    return sim::level(3) + (sim::pwm_permille(10) != 0 ? 1 : 0) +
           (sim::rgb(48) != 0 ? 1 : 0);
  }
};

TEST(Hold, EveryKindOfPartGoesSafeAtTheTimeAndOneWithNoLimitStays) {
  Desk d;
  d.On();
  d.Run(1);  // the round that sees the writes, at 1001
  EXPECT_EQ(d.runner.run_due(d.now), d.now + 500);  // the runner asks to be called then
  d.Run(499);
  EXPECT_EQ(d.Lit(), 3);
  d.Run(1);
  EXPECT_EQ(d.Lit(), 0);
  EXPECT_EQ(d.dimmer.value(), 0u);
  EXPECT_FALSE(d.rgb.is_on());
  EXPECT_EQ(sim::level(4), 1);
  d.Run(5000);  // there is no link, so safe_after is due too
  EXPECT_EQ(d.runner.run_due(d.now), UINT64_MAX);  // and it sleeps again
  d.On();
  d.Run(400);
  EXPECT_EQ(d.Lit(), 3);  // a new write works as before
}

TEST(Hold, ARepeatedWriteOfTheSameValueStartsTheTimeAgainAndARefusedOneDoesNot) {
  Desk d;
  d.On();
  for (int i = 0; i < 10; ++i) {
    d.Run(400);
    EXPECT_EQ(d.Lit(), 3);
    d.On();
  }
  d.Run(400);
  EXPECT_EQ(d.dimmer.set(1001), TPP_LINK_E_INVALID_ARGUMENT);
  d.Run(102);
  EXPECT_EQ(d.Lit(), 0);
}

TEST(Hold, TheCInterfaceIsTheSame) {
  Desk d;
  const tpp_fw_led relay = CHandle(d.relay), rgb = CHandle(d.rgb);
  const tpp_fw_dimmer dimmer = CHandle(d.dimmer);
  for (int i = 0; i < 5; ++i) {
    EXPECT_EQ(tpp_fw_led_set(&relay, true), 0);
    EXPECT_EQ(tpp_fw_led_show(&rgb, 0, 40, 0), 0);
    EXPECT_EQ(tpp_fw_dimmer_set(&dimmer, 300), 0);
    d.Run(450);
    EXPECT_EQ(d.Lit(), 3);
  }
  d.Run(52);
  EXPECT_EQ(d.Lit(), 0);
}

TEST(Hold, AFullAlarmTableChangesNothing) {
  Desk d;
  while (d.runner.once(UINT64_MAX - 1, [](std::uint64_t) {}).ok()) {}
  d.On();
  d.Run(502);
  EXPECT_EQ(d.Lit(), 0);
}

TEST(Hold, AWriteOfAnAlarmCountsButALateRoundDoesNotStretchTheTime) {
  Desk d;
  ASSERT_TRUE(d.runner.every(300, [&d](std::uint64_t) { d.On(); }).ok());
  d.Run(3000);
  EXPECT_EQ(d.Lit(), 3);
  Desk late;
  late.On();
  late.Run(1);
  int lit = -1;
  ASSERT_TRUE(
      late.runner.once(late.now + 600, [&](std::uint64_t) { lit = late.Lit(); }).ok());
  late.now += 5000;  // something kept the task for 5 s
  late.runner.run_due(late.now);
  EXPECT_EQ(lit, 0);  // safe before the application runs again
}

TEST(Hold, InEveryLifeState) {
  Desk crashed(false);  // the crash loop: Safe
  for (std::uint32_t i = 0; i < 3; ++i) {
    Runner r;
    sim::crash();
    sim::warm_restart();
    (void)r.boot(1);
  }
  sim::crash();
  sim::warm_restart();
  ASSERT_TRUE(crashed.runner.start(crashed.now).ok());
  ASSERT_EQ(crashed.runner.life(), Life::Safe);
  crashed.On();
  crashed.Run(502);
  EXPECT_EQ(crashed.Lit(), 0);
  Desk booted(false);  // boot() and no start(): Check
  ASSERT_TRUE(booted.runner.boot(booted.now).ok());
  ASSERT_EQ(booted.runner.life(), Life::Check);
  booted.On();
  booted.Run(502);
  EXPECT_EQ(booted.Lit(), 0);
}

TEST(Hold, AChipThatRefusesIsAskedAgainEverySecond) {
  sim::reset();
  RgbLed led(Wire{"ghost", 64, Role::Output, Active::High, 0, false,
                  500});  // the simulated chip has no pin 64
  Part* const parts[] = {&led};
  Holds holds;
  EXPECT_LT(led.show({1, 0, 0}), 0);
  EXPECT_EQ(holds.serve(parts, 100),
            600u);  // nobody knows what it shows: it has its time too
  EXPECT_EQ(holds.serve(parts, 600), 600u + kHoldRetryMs);
  EXPECT_EQ(holds.serve(parts, 1600), 1600u + kHoldRetryMs);
}

TEST(Hold, TheFramesOfAGlowAreNoWriteAndItStaysSafeUntilTheNextCall) {
  Desk d;
  d.glow.breathe(d.runner, {0, 0, 20}, {0, 0, 90}, 200, 100);
  d.Run(490);
  EXPECT_NE(sim::rgb(48), 0u);
  d.glow.breathe(d.runner, {0, 0, 20}, {0, 0, 90}, 200,
                 100);  // the same again is a new write
  d.Run(490);
  EXPECT_NE(sim::rgb(48), 0u);
  d.Run(20);
  EXPECT_EQ(sim::rgb(48), 0u);
  d.Run(5000);  // there is no link: safe_after makes it safe once more
  const std::size_t sent = sim::action_count();
  d.Run(5000);
  EXPECT_EQ(sim::action_count(), sent);  // no frame lights it again
  d.glow.to(d.runner, {40, 0, 0}, 100);
  EXPECT_EQ(sim::rgb(48), 0u);  // it starts from dark, where it is
  d.Run(200);
  EXPECT_EQ(sim::rgb(48), 0x280000u);
}

}  // namespace
