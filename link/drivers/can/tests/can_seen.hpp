// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/tests/can_seen.hpp What one node of the CAN driver tests saw
 * (the base of Node, can_node.hpp): the publishes, replies, items and events that
 * arrived, and the stream the rig drives. Not shipped. @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_CAN_SEEN_HPP_
#define TPP_LINK_DRIVERS_CAN_CAN_SEEN_HPP_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace can_test {

/// What the application of a node saw, and the state of the streams that Drive moves.
struct NodeSeen {
  /// The items of a reply stream that arrived; the call a server holds for its stream;
  /// the items to send and sent; the items consumed; the latest call issued.
  std::vector<std::vector<std::uint8_t>> items;
  /// The call that the server holds for its stream (0 for none).
  std::uint32_t held_call = 0;
  /// How many items the server sends before it replies, and how many it has sent.
  std::uint32_t stream_items = 10, sent_items = 0;
  /// How many items the caller has consumed.
  std::size_t consumed = 0;
  /// The call id of the latest call issued.
  std::uint32_t last_call = 0;
  /// The node runs its loop every period milliseconds only (1: every millisecond): a slow
  /// application, whose receive queue can overrun.
  std::uint32_t period = 1;
  /// The code of the factory.
  std::int32_t rc = 0;
  /// The payloads of the publishes that arrived.
  std::vector<std::vector<std::uint8_t>> messages;
  /// The payloads of the replies of calls, and their statuses.
  std::vector<std::vector<std::uint8_t>> answers;
  /// The statuses of the calls and of the acknowledged publishes that ended.
  std::vector<std::uint32_t> call_status, pub_status;
  /// The session events seen (TPP_LINK_EV_*).
  std::vector<std::uint32_t> events;
};

}  // namespace can_test

#endif  // TPP_LINK_DRIVERS_CAN_CAN_SEEN_HPP_
