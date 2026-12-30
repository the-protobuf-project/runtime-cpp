// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/mqtt_env.hpp The fixture of the tests against a real
 * broker: TPP_MQTT_BROKER names the program (docs/mqtt.md section 6); Bazel gives it from
 * the flag //link/bazel/external:mqtt_broker, and while that is empty it skips the test;
 * unset in a direct run is a failure that names the flag, a name that is not there fails
 * too. @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_ENV_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_ENV_HPP_

#include <unistd.h>

#include <cstdio>
#include <string>

#include <gtest/gtest.h>

#include "link/drivers/mqtt/broker/mqtt_host.hpp"
#include "link/drivers/mqtt/broker/mqtt_proc.hpp"
#include "link/drivers/mqtt/broker/mqtt_rig.hpp"

namespace mqtt_test {

/// The address of the broker, or of a relay, on a port.
inline std::string Addr(int p) {
  return "127.0.0.1:" + std::to_string(p);
}

/// A test with a broker on 127.0.0.1: the test starts it with the switches it wants.
class Mq : public ::testing::Test {
 protected:
  /// Fails, with one line that names the flag, when TPP_MQTT_BROKER is not set (Bazel
  /// skips the test while the flag is empty); fails, with the command that builds it,
  /// when it names a file that is not there.
  void SetUp() override {
    ASSERT_FALSE(Broker::Path().empty())
        << "TPP_MQTT_BROKER is not set: bazelisk test "
           "--//link/bazel/external:mqtt_broker=PATH_OF_THE_BROKER (docs/mqtt.md section "
           "6)";
    ASSERT_EQ(access(Broker::Path().c_str(), X_OK), 0)
        << Broker::Path()
        << " is not there; build it with: cd link/mqtt/internal/broker (in runtime-go) "
           "&& GOWORK=off GOPROXY=off go build -o /tmp/mqbroker/broker .";
    port = FreePort();
  }
  /// Starts the broker with the switches; true when it listens.
  bool StartBroker(const std::vector<std::string>& flags = {}) {
    return broker.Start(port, flags);
  }
  /// The port of the broker, and the broker.
  int port = 0;
  /// The broker program.
  Broker broker;
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_ENV_HPP_
