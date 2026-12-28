// The fixture of the tests against a real broker: TPP_MQTT_BROKER names the program (docs/mqtt.md section 6); unset is one SKIPPED line and a pass, a name that is not there fails.
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_ENV_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_ENV_HPP_

#include <unistd.h>

#include <cstdio>
#include <string>

#include <gtest/gtest.h>

#include "link/drivers/mqtt/mqtt_host.hpp"
#include "link/drivers/mqtt/mqtt_proc.hpp"
#include "link/drivers/mqtt/mqtt_rig.hpp"

namespace mqtt_test {

/// The address of the broker, or of a relay, on a port.
inline std::string Addr(int p) { return "127.0.0.1:" + std::to_string(p); }

/// A test with a broker on 127.0.0.1: the test starts it with the switches it wants.
class Mq : public ::testing::Test {
 protected:
  /// Skips (once, with a line) when TPP_MQTT_BROKER is not set; fails, with the command that builds it, when it names a file that is not there.
  void SetUp() override {
    static bool said = false;
    if (Broker::Path().empty()) {
      if (!said) std::printf("SKIPPED: TPP_MQTT_BROKER is not set; the tests against a broker did not run (docs/mqtt.md section 6)\n");
      said = true;
      GTEST_SKIP();
    }
    ASSERT_EQ(access(Broker::Path().c_str(), X_OK), 0) << Broker::Path() << " is not there; build it with: cd link/mqtt/internal/broker (in runtime-go) && GOWORK=off GOPROXY=off go build -o /tmp/mqbroker/broker .";
    port = FreePort();
  }
  /// Starts the broker with the switches; true when it listens.
  bool StartBroker(const std::vector<std::string>& flags = {}) { return broker.Start(port, flags); }
  /// The port of the broker, and the broker.
  int port = 0;
  /// The broker program.
  Broker broker;
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_ENV_HPP_
