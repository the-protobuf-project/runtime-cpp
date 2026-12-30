// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_model.h
 * The model of the reassembly fuzz target: what the scripted peer sent for each message
 * (channel, ACKREQ, seq), and the checks that every payload delivered to the application
 * matches it, and that no acknowledged seq is delivered twice.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_REASSEMBLY_MODEL_H_
#define TPP_FUZZ_REASSEMBLY_MODEL_H_

#include <bitset>
#include <cstdint>
#include <map>
#include <vector>

#include "link/fuzz/reassembly/reassembly_wire.h"

namespace tpp_fuzz {

/** Largest payload of the target's link: its max_message. */
inline constexpr std::uint32_t kMaxMessage = 256;

/** What is known of one message the peer sent: the payload positions carried, the lengths
 * and ids it announced. */
struct Sent {
  std::bitset<512> covered; /**< payload positions that some fragment carried */
  /// total_len of a first fragment, or the payload length of a whole message
  std::vector<std::uint32_t> lengths;
  std::vector<std::uint32_t> ids; /**< ids of message headers */
  bool continued = false;         /**< a fragment at an offset above 0 was sent */
};

/** What the receive in progress is about, when the packet is one the model built. */
struct Context {
  /// false for raw bytes: only the size rule is checked
  bool valid = false;
  unsigned channel = 0, ack = 0, seq = 0; /**< the message of the packet in hand */
};

/** The model; one per link. */
class Model {
 public:
  /** Forgets the session: the peer's seq counters and the delivery history start again.
   */
  void NewSession();
  /** Records the fields of a DATA packet that the peer is about to send. */
  void NoteSent(const DataSpec& spec);
  /** Sets what the next receive is about; deliveries counts from 0. */
  void Begin(const Context& context);
  /** An on_message or on_request ran: checks the payload against the model; result is
   * what the handler returned. */
  void Delivered(unsigned channel, std::uint32_t id, unsigned ack,
                 const std::uint8_t* payload, std::uint32_t length, std::int32_t result);
  /** The link sent a final ACK. */
  void FinalAck(unsigned channel, unsigned seq, unsigned status);
  /** Ends the receive and its drain: an acknowledged delivery has its final ACK with the
   * status of the handler's result. */
  void End();
  /** Counts an event for the report at exit: 0 deliveries, 1 acknowledged ones, 2 checked
   * against the model, 3 publishes accepted, 4 publishes that the core answered
   * UNSUPPORTED, 5 sessions opened, 6 sessions lost, 7 final ACKs seen, 8 publishes
   * refused for another reason, 9 deliveries of messages that the peer sent in fragments.
   */
  static void Bump(int which);
  /** The count of an event (see Bump) since the start of the process. */
  static std::uint64_t Total(int which);

 private:
  /** What was sent, by (channel, ACKREQ, seq). */
  std::map<std::uint32_t, Sent> sent_;
  /** The receive in progress. */
  Context context_;
  /** Deliveries in this receive, and those of acknowledged messages. */
  unsigned deliveries_ = 0, acked_ = 0;
  /** True when the final ACK of the delivered message was seen in the drain. */
  bool ack_seen_ = false;
  /** What the handler returned for the delivery in this receive. */
  std::int32_t result_ = 0;
  /** Messages answered with a final ACK, per channel (a repeated ACK is not a new
   * message). */
  std::uint64_t consumed_[16] = {};
  /** consumed_ + 1 at the delivery of each acknowledged seq, 0 when never. */
  std::uint64_t delivered_at_[16][256] = {};
  /** The seq of the last final ACK of each channel, or -1. */
  int last_ack_[16] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
};

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_REASSEMBLY_MODEL_H_
