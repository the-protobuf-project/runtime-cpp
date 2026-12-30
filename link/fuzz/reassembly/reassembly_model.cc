// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_model.cc The model of the reassembly fuzz target
 * (see reassembly_model.h). @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_model.h"

#include <algorithm>

namespace tpp_fuzz {
namespace {

std::uint64_t g_total[10] = {};

/// One key for a channel, an ack flag and a sequence number.
std::uint32_t Key(unsigned channel, unsigned ack, unsigned seq) {
  return (channel << 9) | (ack << 8) | seq;
}

/// True when v holds x.
bool Has(const std::vector<std::uint32_t>& v, std::uint32_t x) {
  return std::find(v.begin(), v.end(), x) != v.end();
}

/** The final ACK status of a handler result (section 7.3): OK, BUSY, NO_HANDLER,
 * UNKNOWN_ID, UNSUPPORTED; anything else MALFORMED. */
unsigned StatusOf(std::int32_t result) {
  switch (result) {
    case 0:
      return 0;
    case -11:
      return 1;  // E_BUSY
    case -7:
      return 3;  // E_UNKNOWN_ID
    case -13:
      return 4;  // E_UNSUPPORTED
    case -12:
      return 6;  // E_NO_HANDLER
    default:
      return 7;
  }
}

}  // namespace

/// Counts one event of kind which, for the report.
void Model::Bump(int which) {
  ++g_total[which];
}

/// How many events of kind which were counted.
std::uint64_t Model::Total(int which) {
  return g_total[which];
}

/// A new session: forgets what was sent and consumed.
void Model::NewSession() {
  sent_.clear();
  std::fill(std::begin(consumed_), std::end(consumed_), 0u);
  std::fill(std::begin(last_ack_), std::end(last_ack_), -1);
  for (auto& row : delivered_at_) {
    std::fill(std::begin(row), std::end(row), 0u);
  }
}

/// Notes a packet that the peer sent: its message, its ids and the bytes it covers.
void Model::NoteSent(const DataSpec& s) {
  Sent& m = sent_[Key(s.channel, s.ack, s.seq)];
  const bool first = s.frag == 0 || s.offset == 0;
  if (first && !Has(m.lengths, s.frag != 0 ? s.total : s.n)) {
    m.lengths.push_back(s.frag != 0 ? s.total : s.n);
  }
  if (first && s.kind <= 1 && !Has(m.ids, s.id)) {
    m.ids.push_back(s.id);
  }
  const std::uint32_t from = s.frag != 0 ? s.offset : 0u;
  m.continued = m.continued || from > 0;
  for (std::uint32_t i = 0; i < s.n && from + i < 512; ++i) {
    m.covered.set(from + i);
  }
}

/// Starts one packet of the peer, with what it carries.
void Model::Begin(const Context& context) {
  context_ = context;
  deliveries_ = acked_ = 0;
  ack_seen_ = false;
}

/// Checks one delivery against what the peer sent.
void Model::Delivered(unsigned channel, std::uint32_t id, unsigned ack,
                      const std::uint8_t* payload, std::uint32_t length,
                      std::int32_t result) {
  ++g_total[0];
  Trace(ack != 0 ? "deliver!" : "deliver", payload, length);
  TPP_FUZZ_CHECK(length <= kMaxMessage);  // never more than max_message
  TPP_FUZZ_CHECK(length == 0 || payload != nullptr);
  TPP_FUZZ_CHECK(channel >= 1 && channel < 4 && ack <= 1);
  TPP_FUZZ_CHECK(++deliveries_ <= 1);  // one packet carries at most one message
  result_ = result;
  if (ack != 0) {
    ++g_total[1];
    ++acked_;
  }
  if (!context_.valid) {
    return;
  }
  TPP_FUZZ_CHECK(channel == context_.channel &&
                 ack == context_.ack);  // the message that the packet in hand belongs to
  const auto it = sent_.find(Key(channel, ack, context_.seq));
  TPP_FUZZ_CHECK(it != sent_.end() && Has(it->second.lengths, length) &&
                 Has(it->second.ids, id));
  for (std::uint32_t i = 0; i < length;
       ++i) {  // the bytes that the fragments carried, in order, every one of them sent
    TPP_FUZZ_CHECK(it->second.covered.test(i) &&
                   payload[i] == Pattern(channel, ack, context_.seq, i));
  }
  ++g_total[2];
  if (it->second.continued) {
    ++g_total[9];
  }
  if (ack == 0) {
    return;
  }
  std::uint64_t& at = delivered_at_[channel][context_.seq];
  TPP_FUZZ_CHECK(at == 0 ||
                 consumed_[channel] + 1 - at >=
                     250);  // the same acknowledged seq twice, with no wrap in between
  at = consumed_[channel] + 1;
}

/// Checks a final ACK of the link: its status is the result of the delivery it answers.
void Model::FinalAck(unsigned channel, unsigned seq, unsigned status) {
  Bump(7);
  if (last_ack_[channel] != static_cast<int>(seq)) {
    ++consumed_[channel];  // a new message was answered; a repeat is the same seq
  }
  last_ack_[channel] = static_cast<int>(seq);
  if (acked_ > 0 && context_.valid && channel == context_.channel &&
      seq == context_.seq) {
    ack_seen_ = true;
    TPP_FUZZ_CHECK(status == StatusOf(result_));
  }
}

/// Ends one packet: an acknowledged delivery must have had its ACK.
void Model::End() {
  if (acked_ > 0 && context_.valid) {
    TPP_FUZZ_CHECK(ack_seen_);  // an acknowledged delivery is answered with its seq
  }
}

}  // namespace tpp_fuzz
