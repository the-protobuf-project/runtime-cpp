// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/channel/fake_messages.h A stand-in for the message layer (messages.c
 * is another module's work): it admits every id, records what is delivered and what an
 * own message ended with, and sends a publish through the channel layer. The channel
 * tests link it in place of messages.c. @ingroup link_tests */
#ifndef TPP_TESTS_CHANNEL_FAKE_MESSAGES_H_
#define TPP_TESTS_CHANNEL_FAKE_MESSAGES_H_

#include <cstdint>
#include <vector>

namespace tpp_test {

// One message handed to the application.
/// One message handed to the application.
struct Delivered {
  /// The channel of the message.
  std::uint32_t channel;
  /// The message kind.
  std::uint32_t kind;
  /// The id of the message.
  std::uint32_t id;
  /// 1 when the message was acknowledged.
  std::uint32_t ackreq;
  /// The payload bytes.
  std::vector<std::uint8_t> payload;
};

// One own message that ended: the final ACK status it ended with and the id it had.
/// One own message that ended.
struct Ended {
  /// The channel of the message.
  std::uint32_t channel;
  /// The id of the message.
  std::uint32_t id;
  /// The final ACK status it ended with.
  std::uint32_t ack_status;
};

// What the fake records, and the answers it gives.
/// What the fake records, and the answers it gives.
struct FakeApp {
  /// Every message handed to the application, in order.
  std::vector<Delivered> delivered;
  /// Every own message that ended, in order.
  std::vector<Ended> ended;
  /// The final ACK status of the admission (step 8 of section 5.4).
  std::uint32_t admit_status =
      0;  // the final ACK status of the admission (step 8 of section 5.4)
  /// The final ACK status the application answers at completion.
  std::uint32_t deliver_status =
      0;  // the final ACK status the application answers at completion
};

// The one FakeApp of the test binary.
/// The one FakeApp of the test binary.
FakeApp& App();

// Puts the FakeApp back to its start state (call it in SetUp).
/// Puts the FakeApp back to its start state (call it in SetUp).
void ResetApp();

}  // namespace tpp_test

#endif  // TPP_TESTS_CHANNEL_FAKE_MESSAGES_H_
