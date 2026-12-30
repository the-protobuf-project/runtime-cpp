// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_test.cpp app_c_test.cpp: the C interface
 * (tpp/firmware/app/app.h) over the real library on the simulated chip: C code blinks
 * both kinds of LED from an alarm, gets the posted records, and every wrong pointer is
 * refused. @ingroup fw_app */
#include "app_c_owner.h"
#include "gtest/gtest.h"
#include "tpp/firmware/app/app_c.hpp"
#include "tpp/hw_sim.hpp"

using tpp::fw::CHandle;
using tpp::fw::RpcOf;
using tpp::fw::Runner;
using tpp::link::Rpc;
namespace sim = tpp::fw::sim;

namespace {
/// An LED that is lit by the low level.
constexpr tpp::fw::Wire kWire{"led", 5,    tpp::fw::Role::Output, tpp::fw::Active::Low,
                              1,     false};

/// Runs the C owner's blink on the LED: on after one period, off after two, still after a
/// cancel.
template <class L> void Blinks() {
  sim::reset();
  Runner runner;
  L led{kWire};
  ASSERT_TRUE(runner.wire({&kWire, 1}).ok());
  ASSERT_TRUE(runner.add(led).ok());
  ASSERT_TRUE(runner.start(1000).ok());
  owner o{};
  o.led = CHandle(led);
  o.runner = CHandle(runner);
  std::uint32_t id = 0;
  ASSERT_EQ(owner_start(&o, 100, &id), TPP_LINK_OK);
  EXPECT_FALSE(led.is_on());
  runner.run_due(1100);
  EXPECT_TRUE(led.is_on());
  EXPECT_TRUE(tpp_fw_led_is_on(&o.led));
  EXPECT_EQ(o.last_ms, 1100u);
  EXPECT_EQ(tpp_fw_runner_now(o.runner), 1100u);
  runner.run_due(1200);
  EXPECT_FALSE(led.is_on());
  EXPECT_EQ(tpp_fw_led_status(&o.led), TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_runner_cancel(o.runner, id), TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_runner_cancel(o.runner, id), TPP_LINK_E_NOT_FOUND);
  runner.run_due(1300);
  EXPECT_EQ(o.alarms, 2u);
}

TEST(AppC, CCodeBlinksAPlainLed) {
  Blinks<tpp::fw::Led>();
}

TEST(AppC, TheSameCCodeBlinksAnRgbLed) {
  Blinks<tpp::fw::RgbLed>();
}

TEST(AppC, AColourReachesAnRgbLedAndAPlainLedSaysItHasNone) {
  sim::reset();
  tpp::fw::RgbLed rgb{kWire};
  tpp::fw::Led plain{kWire};
  const tpp_fw_led colour = CHandle(rgb);
  const tpp_fw_led one = CHandle(plain);
  EXPECT_EQ(tpp_fw_led_show(&colour, 1, 2, 3), TPP_LINK_OK);
  EXPECT_EQ(sim::rgb(5), 0x010203u);
  EXPECT_TRUE(tpp_fw_led_is_on(&colour));
  EXPECT_EQ(tpp_fw_led_show(&one, 1, 2, 3), TPP_LINK_E_UNSUPPORTED);
}

TEST(AppC, RecordsReachTheCFunctionAndTheLibrarysBitIsRefused) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(1000).ok());
  owner o{};
  o.runner = CHandle(runner);
  EXPECT_EQ(tpp_fw_runner_life(o.runner), TPP_FW_LIFE_LINK_WAIT);
  ASSERT_EQ(owner_start(&o, 100, nullptr), TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_runner_post(o.runner, 7, 42), TPP_LINK_OK);
  runner.run_due(1001);
  EXPECT_EQ(o.what, 7u);
  EXPECT_EQ(o.value, 42u);
  EXPECT_EQ(tpp_fw_runner_post_from_isr(o.runner, 8, 43), TPP_LINK_OK);
  runner.run_due(1002);
  EXPECT_EQ(o.what, 8u);
  EXPECT_EQ(tpp_fw_runner_post(o.runner, tpp::fw::kLibraryRecord | 1u, 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_post_from_isr(o.runner, tpp::fw::kLibraryRecord, 0),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_on_record(o.runner, nullptr, nullptr), TPP_LINK_OK);
  EXPECT_EQ(tpp_fw_runner_post(o.runner, 9, 1), TPP_LINK_OK);
  runner.run_due(1003);
  EXPECT_EQ(o.what, 8u);  // nobody listens any more
}

TEST(AppC, AnAlarmOnceRunsOnceAndAFullTableSaysSo) {
  sim::reset();
  Runner runner;
  ASSERT_TRUE(runner.start(1000).ok());
  tpp_fw_runner* r = CHandle(runner);
  std::uint32_t runs = 0;
  const tpp_fw_alarm_fn count = [](void* user, std::uint64_t) {
    ++*static_cast<std::uint32_t*>(user);
  };
  ASSERT_EQ(tpp_fw_runner_once(r, 1010, count, &runs, nullptr), TPP_LINK_OK);
  runner.run_due(1010);
  runner.run_due(2000);
  EXPECT_EQ(runs, 1u);
  std::int32_t rc = TPP_LINK_OK;
  for (int i = 0; i < 64 && rc == TPP_LINK_OK; ++i) {
    rc = tpp_fw_runner_once(r, 9999, count, &runs, nullptr);
  }
  EXPECT_EQ(rc, TPP_LINK_E_WOULD_BLOCK);
}

TEST(AppC, NullsAreRefused) {
  Runner runner;
  tpp_fw_runner* r = CHandle(runner);
  const tpp_fw_led empty{};
  for (const tpp_fw_led* led : {static_cast<const tpp_fw_led*>(nullptr), &empty}) {
    EXPECT_EQ(tpp_fw_led_set(led, true), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_EQ(tpp_fw_led_show(led, 1, 1, 1), TPP_LINK_E_INVALID_ARGUMENT);
    EXPECT_FALSE(tpp_fw_led_is_on(led));
    EXPECT_EQ(tpp_fw_led_status(led), TPP_LINK_E_INVALID_ARGUMENT);
  }
  const tpp_fw_alarm_fn nothing = [](void*, std::uint64_t) {};
  EXPECT_EQ(tpp_fw_runner_once(r, 1, nullptr, nullptr, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_once(nullptr, 1, nothing, nullptr, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_every(r, 0, nothing, nullptr, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_cancel(nullptr, 1), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_on_record(nullptr, nullptr, nullptr),
            TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_post(nullptr, 1, 1), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_restart(nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_fw_runner_now(nullptr), 0u);
  EXPECT_EQ(tpp_fw_runner_life(nullptr), TPP_FW_LIFE_BOOT);
  tpp_fw_runner_feed(nullptr);
}

TEST(AppC, AHandlersNumberIsTheStatusOfTheCall) {
  EXPECT_EQ(RpcOf(0), Rpc::Ok);
  EXPECT_EQ(RpcOf(TPP_LINK_STATUS_INVALID_ARGUMENT), Rpc::InvalidArgument);
  EXPECT_EQ(static_cast<std::uint32_t>(RpcOf(16)), 16u);
  EXPECT_EQ(RpcOf(17), Rpc::Internal);
  EXPECT_EQ(RpcOf(TPP_LINK_E_IO), Rpc::Internal);
}

}  // namespace
