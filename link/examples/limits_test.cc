// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/limits_test.cc What the thermometer device
 * (thermometer/device.hpp) does with an interval outside its contract (kMinIntervalMs to
 * kMaxIntervalMs, decided 2026-12-28): SetInterval below, above, or 0 ends with
 * InvalidArgument and no response and changes nothing; just below, at and just above each
 * limit are tested. A wire in memory, the time given by hand. @ingroup link_examples */
#include <cstdint>
#include <optional>

#include "gtest/gtest.h"
#include "link/drivers/memory/memory.hpp"
#include "link/examples/thermometer/device.hpp"

namespace {

using namespace tpp::link;
using namespace thermometer;

/// Two links over one wire in memory, the device serving SetInterval.
class LimitsTest : public testing::Test {
 protected:
  // Both links over one wire; the device serves SetInterval.
  void SetUp() override {
    auto made_device = memory::Connect(device_store_, wire_.a(), kConfig);
    auto made_app = memory::Connect(app_store_, wire_.b(), kConfig);
    ASSERT_TRUE(made_device && made_app);
    device_.emplace(made_device.value());
    app_ = made_app.value();
    ASSERT_TRUE(device_->Start());
    for (int i = 0; i < 200 && app_->state() != State::Open; ++i) {
      Round();
    }
    ASSERT_EQ(app_->state(), State::Open);
  }

  // One round of both sides (a millisecond for each).
  void Round() {
    device_.value().Step(now_);
    app_.pump(now_);
    ++now_;
  }

  // Asks SetInterval(ms) and waits for the end of the call.
  void Ask(std::uint32_t ms) {
    ended_ = false;
    auto started = app_->call(
        kSetInterval, Interval{ms}, 1000,
        [this](const Outcome<Interval>& o) {
          ended_ = true, status_ = o.status, answered_ = o.value.ms;
        },
        now_);
    ASSERT_TRUE(started);
    call_ = std::move(started.value());
    for (int i = 0; i < 200 && !ended_; ++i) {
      Round();
    }
    ASSERT_TRUE(ended_) << ms << " ms";
  }

  memory::Wire<244> wire_;
  Storage<kLimits> device_store_, app_store_;
  std::optional<Device> device_;
  Connection app_;
  Call call_;
  std::uint64_t now_ = 1000;
  bool ended_ = false;
  Rpc status_ = Rpc::Unavailable;
  std::uint32_t answered_ = 0;
};

// A refusal answers InvalidArgument with no response, and the interval in use and the
// count of calls served stay.
TEST_F(LimitsTest, OutsideTheContractIsRefusedAndChangesNothing) {
  Ask(250);
  ASSERT_EQ(status_, Rpc::Ok);
  ASSERT_EQ(device_.value().interval_ms(), 250U);
  for (const std::uint32_t ms : {0U, 1U, 99U, kMaxIntervalMs + 1U, 61000U, 4294967295U}) {
    Ask(ms);
    EXPECT_EQ(status_, Rpc::InvalidArgument) << ms << " ms";
    EXPECT_EQ(answered_, 0U) << ms << " ms: no response";
    EXPECT_EQ(device_.value().interval_ms(), 250U)
        << ms << " ms changed the interval in use";
    EXPECT_EQ(device_.value().served(), 1U) << ms << " ms was counted as served";
  }
}

// The limits themselves, and the value next to each, are accepted and answered as asked.
TEST_F(LimitsTest, TheLimitsAreAccepted) {
  std::uint32_t served = 0;
  for (const std::uint32_t ms : {kMinIntervalMs, kMinIntervalMs + 1U, 1000U,
                                 kMaxIntervalMs - 1U, kMaxIntervalMs}) {
    Ask(ms);
    EXPECT_EQ(status_, Rpc::Ok) << ms << " ms";
    EXPECT_EQ(answered_, ms);
    EXPECT_EQ(device_.value().interval_ms(), ms);
    EXPECT_EQ(device_.value().served(), ++served);
  }
}

}  // namespace
