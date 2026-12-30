// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/finish_test.cc The loop of the thermometer device must not end on
 * the acknowledgement alone. The app calls SetInterval once the session is open, and its
 * acknowledgement of the first reading may reach the device before that call does: a loop
 * that waits for one acknowledged reading then ends with the call unanswered, and the app
 * times out (the flake of thermometer_loop_test: the loop ended with one reading
 * acknowledged and no call served). Here the order is fixed: a wire in memory, the time
 * given by hand, and the app makes its call only when the test says so.
 * @ingroup link_examples */
#include <cstdint>
#include <optional>
#include <utility>

#include "gtest/gtest.h"
#include "link/drivers/memory/memory.hpp"
#include "link/examples/thermometer/device.hpp"

namespace {

using namespace tpp::link;
using namespace thermometer;

// Both links over one wire. The fixture lives on the heap, so the two storages need no
// static.
class FinishTest : public testing::Test {
 protected:
  // Makes both links and registers the handlers; the app only keeps what it reads.
  void SetUp() override {
    auto made_device = memory::Connect(device_store_, wire_.a(), kConfig);
    auto made_app = memory::Connect(app_store_, wire_.b(), kConfig);
    ASSERT_TRUE(made_device && made_app);
    device_.emplace(made_device.value());
    app_ = made_app.value();
    ASSERT_TRUE(device_->Start());
    ASSERT_TRUE(app_->on(kReading, [this](const Reading&) { ++read_; }));
  }

  // One round of both sides at the time now (a millisecond for each round).
  void Round() {
    device_.value().Step(now_);
    app_.pump(now_);
    ++now_;
  }

  // The app asks for an interval of 500 ms; the answer comes in replied_.
  void StartCall() {
    auto started = app_->call(
        kSetInterval, Interval{500}, 1000,
        [this](const Outcome<Interval>& o) { replied_ = o.ok(); }, now_);
    ASSERT_TRUE(started);
    call_ = std::move(started.value());
  }

  memory::Wire<244> wire_;
  Storage<kLimits> device_store_, app_store_;
  std::optional<Device> device_;
  Connection app_;
  Call call_;
  std::uint64_t now_ = 1000;
  std::uint32_t read_ = 0;
  bool replied_ = false;
};

// The acknowledgement of the reading reaches the device and no call has: the count of
// readings is reached, the loop must go on until the call is served.
TEST_F(FinishTest, AcknowledgementFirstIsNotTheEnd) {
  for (int i = 0; i < 100 && device_.value().acknowledged() == 0; ++i) {
    Round();
  }
  ASSERT_EQ(device_.value().acknowledged(), 1U);
  ASSERT_EQ(read_, 1U);
  EXPECT_EQ(device_.value().served(), 0U);
  EXPECT_TRUE(device_.value().Finished(
      1, 0));  // what the loop waited for before: one reading acknowledged
  EXPECT_FALSE(device_.value().Finished(1, 1));  // what it waits for now
  EXPECT_FALSE(device_.value().Finished(0, 1));
  EXPECT_FALSE(device_.value().Finished(0, 0));  // nothing asked for: no end
  StartCall();
  for (int i = 0; i < 100 && !replied_; ++i) {
    Round();
  }
  EXPECT_TRUE(replied_);
  EXPECT_EQ(device_.value().served(), 1U);
  EXPECT_EQ(device_.value().interval_ms(), 500U);
  EXPECT_TRUE(device_.value().Finished(1, 1));
  EXPECT_TRUE(device_.value().Finished(0, 1));
  EXPECT_FALSE(device_.value().Finished(2, 1));
}

}  // namespace
