// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/messages/rig_types.h What the rig of the message layer tests (rig.h)
 * is made of: the byte string, the settings of a rig and the record of a delivered
 * message. @ingroup link_tests */
#ifndef TPP_TESTS_MESSAGES_RIG_TYPES_H_
#define TPP_TESTS_MESSAGES_RIG_TYPES_H_

#include <cstdint>
#include <vector>

#include "tpp/link.h"

namespace tpp_test {

/// A byte string.
using Bytes = std::vector<std::uint8_t>;

/// The settings of a rig.
struct Opts {
  /// The codec list of this side.
  std::vector<std::uint8_t> codecs = {TPP_LINK_CODEC_PROTOBUF};
  /// The single codec the peer offers in its SETUP.
  std::uint8_t peer_codec = TPP_LINK_CODEC_PROTOBUF;
  /// False: no on_message callback is set.
  bool handler = true;
  /// Own max_message (0 = default 1024).
  std::uint32_t max_message = 0;
};

/// One message handed to on_message.
struct Got {
  /// The channel.
  std::uint32_t channel;
  /// The id.
  std::uint32_t id;
  /// 1 when the message was acknowledged.
  std::uint32_t ack;
  /// The payload.
  Bytes payload;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_MESSAGES_RIG_TYPES_H_
