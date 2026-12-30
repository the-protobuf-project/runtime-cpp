// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/service/rig.hpp The two programs of generator.md 12.11 on one wire in
 * memory, and a clock that a test moves. @ingroup link_tests */
#ifndef TPP_TESTS_SERVICE_RIG_HPP_
#define TPP_TESTS_SERVICE_RIG_HPP_

#include "host_program.hpp"

namespace tpp_test::svc {

/// The two programs on one wire; the device on end device_end.
struct Rig {
  memory::Wire<244> wire;    ///< The wire.
  DeviceProgram device;      ///< The device.
  HostProgram host;          ///< The host.
  std::uint64_t now = 1000;  ///< The clock in milliseconds.
  /// Starts both programs, the device on end 0 or 1 of the wire.
  bool Start(int device_end) {
    return wire.status().ok() && device.Start(device_end == 0 ? wire.a() : wire.b()) &&
           host.Start(device_end == 0 ? wire.b() : wire.a());
  }
  /// Steps both programs a millisecond at a time until done() or ms have passed.
  template <class F> bool RunUntil(const F& done, std::uint32_t ms = 20000) {
    for (std::uint32_t i = 0; i < ms && !done(); ++i, ++now) {
      device.Step(now);
      host.Step(now);
    }
    return done();
  }
  /// Closes both ends before the wire goes.
  ~Rig() {
    host.Close();
    device.Close();
  }
};

}  // namespace tpp_test::svc

#endif  // TPP_TESTS_SERVICE_RIG_HPP_
