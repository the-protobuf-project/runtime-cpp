// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/can_rawbus.hpp A simulated bus for raw nodes
 * (can_raw.hpp): a clock that moves one millisecond at a time, the nodes' passes, and a
 * tap that records every frame it hears. Not shipped. @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_CAN_RAWBUS_HPP_
#define TPP_LINK_DRIVERS_CAN_CAN_RAWBUS_HPP_

#include <cstdint>
#include <vector>

#include "link/drivers/can/tests/can_raw.hpp"
#include "link/platforms/stacks/can/sim/sim.h"

namespace can_test {

/// A frame that a tap saw: when (ms), and its identifier and data.
struct Seen {
  /// The virtual time, in ms, at which the tap read it.
  std::uint64_t t;
  /// The identifier.
  std::uint32_t id;
  /// The data bytes.
  std::vector<std::uint8_t> data;
};

/// A simulated bus, a clock that moves one millisecond at a time, raw nodes, and a tap
/// that records every frame it hears.
class RawBus {
 public:
  /// A bus at 500 kbit/s.
  RawBus() {
    tpp_can_sim_init(&bus, 500000);
  }
  /// Attaches a raw node as node number idx and starts its driver; the code of its Start.
  std::int32_t Add(Raw* n, std::uint32_t idx) {
    nodes_.push_back(n);
    tpp_can_sim_attach(&bus, idx, &n->port);
    return n->Start();
  }
  /// Attaches the tap as node number idx.
  void AddTap(std::uint32_t idx) {
    tpp_can_sim_attach(&bus, idx, &tap_);
  }
  /// Runs ms milliseconds: the bus, the tap, then every node's pass, in rounds so that
  /// frames can follow each other within a millisecond.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; i++) {
      now++;
      for (int round = 0; round < 6; round++) {
        tpp_can_sim_run(&bus, now);
        for (tpp_can_event e; tpp_can_next(&tap_, &e) == 1;) {
          if (e.kind == TPP_CAN_EV_FRAME) {
            seen.push_back(
                {now, e.frame.id,
                 std::vector<std::uint8_t>(e.frame.data, e.frame.data + e.frame.len)});
          }
        }
        for (Raw* n : nodes_) {
          if (now % n->period == 0) {
            n->Pass();
          }
        }
      }
    }
  }
  /// The bus.
  tpp_can_sim bus;
  /// The time in ms.
  std::uint64_t now = 0;
  /// The frames the tap heard.
  std::vector<Seen> seen;

 private:
  /// The nodes, and the port of the tap.
  std::vector<Raw*> nodes_;
  /// The port of the tap.
  tpp_can tap_ = {};
};

}  // namespace can_test

#endif  // TPP_LINK_DRIVERS_CAN_CAN_RAWBUS_HPP_
