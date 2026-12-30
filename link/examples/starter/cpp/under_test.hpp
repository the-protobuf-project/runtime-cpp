// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/examples/starter/cpp/under_test.hpp The device under test of the replay rig (replay_rig.hpp): one interface for the calls a test needs, over the C++ device (device.hpp) or the C one (device.c, through c_rig.h). @ingroup link_examples */
#ifndef STARTER_CPP_UNDER_TEST_HPP_
#define STARTER_CPP_UNDER_TEST_HPP_

#include <cstdint>
#include <optional>

#include "c_rig.h"
#include "device.hpp"
#include "link/drivers/memory/memory.hpp"

namespace starter_test {

/// A starter device behind the calls that a test needs, so that one scenario runs against the C device and the C++ device.
class DeviceUnderTest {
 public:
  /// Not copyable.
  DeviceUnderTest() = default;
  /// Not copyable.
  DeviceUnderTest(const DeviceUnderTest&) = delete;
  /// Not assignable.
  DeviceUnderTest& operator=(const DeviceUnderTest&) = delete;
  virtual ~DeviceUnderTest() = default;  ///< Close() comes first: the scene calls it.
  /// Builds the device on this end of the wire and starts it at time now; false when anything was refused.
  virtual bool Open(const tpp::link::memory::End& end, std::uint64_t now) = 0;
  virtual void Close() = 0;  ///< Closes the link of the device, while the wire is still there.
  /// One turn of the loop of the device at time now.
  virtual void Turn(std::uint64_t now) = 0;
  /// The readings taken so far.
  virtual std::uint32_t Readings() const = 0;
  /// How many replays the device said it finished with Ok.
  virtual std::uint32_t Finished() const = 0;
  /// The requests that the link of the device answered with BUSY (the host sends them again).
  virtual std::uint32_t Busy() const = 0;
  /// The replies that the link of the device keeps for the core now; -1 for the C device, which keeps them in the slots of its service and has no count to ask.
  virtual int Parked() const = 0;
};

/// The C++ device (device.hpp) over a link with limits L.
template <tpp::link::Limits L> class CppDevice final : public DeviceUnderTest {
 public:
  /// See DeviceUnderTest::Open.
  bool Open(const tpp::link::memory::End& end, std::uint64_t now) override {
    const auto made = tpp::link::memory::Connect(storage_, end, starter::kConfig);
    if (!made) {
      return false;
    }
    conn_ = made.value();
    device_.emplace(conn_, starter::Device::Hooks{.user = this,
                                                  .temperature = [](void*) { return 2000; },
                                                  .note =
                                                      [](void* self, const starter::Note& n) {
                                                        if (n.kind == starter::Note::Kind::ReplayFinished) {
                                                          ++static_cast<CppDevice*>(self)->finished_;
                                                        }
                                                      }});
    return device_->Start(now).ok();
  }
  /// See DeviceUnderTest::Turn.
  void Turn(std::uint64_t now) override {
    (void)device_->Step(now);
  }
  /// See DeviceUnderTest::Readings.
  std::uint32_t Readings() const override {
    return device_->total();
  }
  /// See DeviceUnderTest::Finished.
  std::uint32_t Finished() const override {
    return finished_;
  }
  /// See DeviceUnderTest::Busy.
  std::uint32_t Busy() const override {
    tpp_link_counters c{};
    return conn_->counters(c).ok() ? c.refused_busy : 0U;
  }
  /// See DeviceUnderTest::Parked.
  int Parked() const override {
    return static_cast<int>(conn_->parked_replies());
  }
  /// See DeviceUnderTest::Close.
  void Close() override {
    conn_.close();
  }

 private:
  tpp::link::Storage<L> storage_;          ///< The memory of the link.
  tpp::link::Connection conn_;             ///< The link of the device.
  std::optional<starter::Device> device_;  ///< The device, made when the link is.
  std::uint32_t finished_ = 0;             ///< Replays noted as finished.
};

/// The C device (device.c, through c_rig.h).
class CDevice final : public DeviceUnderTest {
 public:
  /// See DeviceUnderTest::Open.
  bool Open(const tpp::link::memory::End& end, std::uint64_t now) override {
    return c_rig_open(end.pair, end.index, now) == 0;
  }
  /// See DeviceUnderTest::Turn.
  void Turn(std::uint64_t now) override {
    c_rig_turn(now);
  }
  /// See DeviceUnderTest::Readings.
  std::uint32_t Readings() const override {
    return c_rig_readings();
  }
  /// See DeviceUnderTest::Finished.
  std::uint32_t Finished() const override {
    return c_rig_finished();
  }
  /// See DeviceUnderTest::Busy.
  std::uint32_t Busy() const override {
    return c_rig_busy();
  }
  /// See DeviceUnderTest::Parked.
  int Parked() const override {
    return -1;
  }
  /// See DeviceUnderTest::Close.
  void Close() override {
    c_rig_close();
  }
};

}  // namespace starter_test

#endif  // STARTER_CPP_UNDER_TEST_HPP_
