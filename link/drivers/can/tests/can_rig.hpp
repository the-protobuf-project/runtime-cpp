// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/can_rig.hpp A rig for the CAN driver tests: nodes on a
 * simulated bus, each a link over the driver, and a clock that moves one millisecond at a
 * time. Not shipped. @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_CAN_RIG_HPP_
#define TPP_LINK_DRIVERS_CAN_CAN_RIG_HPP_

#include <cstdint>
#include <memory>
#include <vector>

#include "link/drivers/can/tests/can_node.hpp"

namespace can_test {

/// A bus and the clock; the test adds nodes and runs time.
class Rig {
 public:
  /// A bus at bit_rate bits per second.
  explicit Rig(std::uint32_t bit_rate = 500000) {
    tpp_can_sim_init(&bus, bit_rate);
  }
  /// Adds a node (see Node) and returns it.
  Node& Add(std::uint32_t tx, std::uint32_t rx, std::uint32_t flags,
            std::uint32_t unit = 244, std::uint32_t bs = 0, std::uint32_t stmin = 0,
            std::uint32_t hand = 1, std::uint32_t short_by = 0) {
    nodes.push_back(std::make_unique<Node>(&bus, static_cast<std::uint32_t>(nodes.size()),
                                           tx, rx, flags, unit, bs, stmin, hand,
                                           short_by));
    return *nodes.back();
  }
  /// Runs ms milliseconds, one at a time: the bus, then every node's step.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; i++) {
      now++;
      for (int round = 0; round < 6;
           round++) {  // the application loops faster than a millisecond: the bus carries
                       // what its time allows
        tpp_can_sim_run(&bus, now);
        for (auto& n : nodes) {
          if (now % n->period != 0) {
            continue;
          }
          n->now_ = now;
          if (n->open()) {
            n->Drive(now);
          }
          std::uint64_t next = 0;
          (void)tpp_link_conn_step(n->conn(), now, &next);
        }
      }
    }
  }
  /// Runs until the predicate holds or ms pass; true when it held.
  template <class F> bool Until(F pred, std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms && !pred(); i += 5) {
      Run(5);
    }
    return pred();
  }
  /// The bus.
  tpp_can_sim bus;
  /// The time in ms.
  std::uint64_t now = 0;
  /// The nodes.
  std::vector<std::unique_ptr<Node>> nodes;
};

}  // namespace can_test

#endif  // TPP_LINK_DRIVERS_CAN_CAN_RIG_HPP_
