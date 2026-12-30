// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/rig/example_device.cc The C++ device of api.md section 1.2, made
 * to compile (and, in main_test.cc's cousin, to run). main() never returns, as on a
 * device. @ingroup link_tests */
#include <algorithm>

#include <tpp/link.hpp>
#include "link/tests/cpp/rig/example_support.hpp"
#include "link/tests/cpp/rig/thermo_codec.hpp"  // Reading{centi_c, uptime_s}, Interval{ms}, their CodecFor<> specialisations

using namespace tpp::link;
constexpr Topic<Reading> kReading{.id = 32, .channel = 1};
constexpr Method<Interval, Interval> kSetInterval{.id = 33, .channel = 2};
constexpr Limits kLimits{.max_packet = 244,
                         .mtu = 20,
                         .channels = 3,
                         .max_message = 256,
                         .rx_slots = 1,
                         .tx_slots = 1,
                         .max_calls = 2,
                         .handlers = 2};

/// The device of the example: serves SetInterval and publishes a Reading every interval,
/// forever.
int main() {
  Ble ble;  // a Transport: facts, send, receive
  Link<kLimits> link{{.names = {.count = 2, .digest = kNamesDigest},
                      .schema_digest = kSchemaDigest,
                      .codecs = {Codec::Protobuf}},
                     ble.facts()};
  std::uint32_t interval_ms = 2000;
  link.serve(kSetInterval, [&](const Interval& req, Reply<Interval> reply) -> Status {
    if (!reply.ok(req)) {
      return Status::Busy;  // nothing done yet: the caller sends it again
    }
    interval_ms = req.ms;
    return Status::Ok;
  });
  std::uint64_t next_reading = 0;
  for (;;) {
    auto now = board::ms();
    if (now >= next_reading) {  // an error (NOT_OPEN, WOULD_BLOCK): retry soon
      next_reading =
          now +
          (link.publish(kReading, Reading{.centi_c = 2150, .uptime_s = board::uptime_s()},
                        now)
               ? interval_ms
               : 50);
    }
    board::sleep_until(std::min(
        link.pump(ble, now),
        next_reading));  // pump: receive, tick, poll_send, send; keeps a refused unit
  }
}
