// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/mqtt_peer.cc A peer of the MQTT driver for a run
 * against another runtime through a broker (docs/mqtt.md section 7): mqtt_peer
 * device|host BROKER ID [SECONDS]. It opens the session, publishes 30 bytes acknowledged,
 * calls the echo method (id 33) on channel 2 (a device) or 3 (a host) with 2500 bytes
 * (fragmented), answers the calls of the other end and prints one RESULT line; the exit
 * status is 0 when everything the peer asked for was done and the other end's publish and
 * call arrived. The link is Raw, 3 names, schema 0xBCA9AFE5. @ingroup link_mqtt */
#include <cstdio>
#include <cstdlib>
#include <string>

#include "link/drivers/mqtt/broker/mqtt_host.hpp"

namespace {

using namespace mqtt_test;

/// The payload of a call: 2500 bytes that depend on the seed.
Bytes Big(std::uint8_t seed) {
  Bytes b(2500);
  for (std::size_t i = 0; i < b.size(); i++) {
    b[i] = static_cast<std::uint8_t>(seed + i * 7);
  }
  return b;
}

/// Runs the peer's actions on its link while stepping step; true when all the results are
/// in.
bool Run(App& a, const std::function<void()>& step, std::uint32_t seconds,
         std::uint32_t channel) {
  if (!Until(step, [&] { return a.Open(); }, 15000)) {
    return false;
  }
  bool called = false, pubbed = false;
  const std::uint64_t end = tpp_os_now_ms() + seconds * 1000ull;
  while (tpp_os_now_ms() < end) {
    step();
    if (!pubbed && a.Publish(Bytes(30, 0x11), true) == 0) {
      pubbed = true;
    }
    if (!called && a.Call(Big(9), 33, channel) == 0) {
      called = true;
    }
    if (pubbed && called && !a.pub_status.empty() && !a.call_status.empty() &&
        !a.messages.empty() && a.handled > 0) {
      break;
    }
    usleep(500);
  }
  Until(step, [] { return false; }, 300);
  const bool ok = !a.pub_status.empty() && a.pub_status[0] == 0 &&
                  !a.call_status.empty() && a.call_status[0] == 0 && !a.answers.empty() &&
                  a.answers[0] == Big(9) && !a.messages.empty() && a.handled > 0;
  std::printf(
      "RESULT C %s: publish %s, call %s, publishes received %zu, calls answered %u\n",
      ok ? "OK" : "FAILED",
      a.pub_status.empty()   ? "no result"
      : a.pub_status[0] == 0 ? "ok"
                             : "failed",
      a.call_status.empty()    ? "no result"
      : a.answers[0] == Big(9) ? "echoed"
                               : "wrong",
      a.messages.size(), a.handled);
  return ok;
}

}  // namespace

/// Runs a device or a host against the broker for some seconds and exchanges a publish
/// and a call; 0 when both worked.
int main(int argc, char* const* argv) {
  if (argc < 4) {
    return 2;
  }
  const std::string mode = argv[1], broker = argv[2], id = argv[3];
  g_codec = 0;  // Raw
  const std::uint32_t seconds =
      argc > 4 ? static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 10)) : 20;
  if (mode == "device") {
    Device d(broker, id, {}, 1);
    if (d.Start() != 0) {
      return 3;
    }
    return Run(d.app, [&] { d.Step(); }, seconds, 2) ? 0 : 1;
  }
  Host h(broker, "c-host", {}, {});
  if (h.Start() != 0) {
    return 3;
  }
  const bool opened = Until([&] { h.Step(); }, [&] { return !h.peers.empty(); }, 30000);
  if (!opened) {
    return 4;
  }
  return Run(h.peers[0]->app, [&] { h.Step(); }, seconds, 3) ? 0 : 1;
}
