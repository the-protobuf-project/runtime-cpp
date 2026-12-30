// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_input.cc What goes into the link under test (see
 * reassembly_link.h): a packet of the peer wrapped for the binding, wire bytes given in
 * pieces, and a publish checked against the order of section 6.7. @ingroup link_fuzz */
#include <algorithm>

#include "link/fuzz/reassembly/reassembly_link.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

}  // namespace

/// The packet as the binding carries it: with the nonces, a CRC or a COBS frame.
Bytes Harness::Wrap(const Bytes& packet) {
  if (params.binding == Binding::kPlainReliable ||
      params.binding == Binding::kPlainLossy) {
    return packet;
  }
  Bytes content = packet, prefix(8, 0);
  if (!packet.empty() &&
      ((packet[0] >> 4) & 3u) !=
          0) {  // DATA and ACK: the sender's nonce, then the receiver's (section 4.3)
    for (int i = 0; i < 4; ++i) {
      prefix[static_cast<std::size_t>(i)] =
          static_cast<std::uint8_t>(peer_nonce >> (8 * i));
      prefix[4U + static_cast<std::size_t>(i)] =
          static_cast<std::uint8_t>(link_nonce >> (8 * i));
    }
  }
  const u32 crc = Crc32(content, Crc32(prefix));
  for (int i = 0; i < 4; ++i) {
    content.push_back(static_cast<std::uint8_t>(crc >> (8 * i)));
  }
  if (params.binding == Binding::kCrc) {
    return content;
  }
  Bytes frame = CobsEncode(content);
  frame.push_back(0);
  if (!sent_any_ || now - last_send_ >= 100) {
    frame.insert(frame.begin(), 0);  // the idle-gap 00 of section 4.4
  }
  return frame;
}

/// Gives wire to the link: one datagram, or a stream cut in pieces.
void Harness::Receive(const Bytes& wire, unsigned chunk) {
  const bool stream = params.binding == Binding::kStream;
  sent_any_ = true;
  last_send_ = now;
  Trace("peer->", wire.data(), wire.size());
  for (std::size_t pos = 0;
       pos < wire.size() ||
       pos == 0;) {  // a datagram is one unit; a stream is cut in pieces of 1..13 bytes
    const std::size_t take =
        !stream || chunk % 5 == 0
            ? wire.size()
            : std::min<std::size_t>(1 + (chunk + pos) % 13, wire.size() - pos);
    TPP_FUZZ_CHECK(tpp_link_receive(link_, wire.data() + pos, static_cast<u32>(take),
                                    now) == TPP_LINK_OK);
    if (take == 0) {
      break;
    }
    pos += take;
  }
}

/// Publishes len bytes of the pattern on channel and tells the model.
void Harness::Publish(unsigned channel, unsigned ack, u32 id, u32 len) {
  Bytes payload(len);
  for (u32 i = 0; i < len; ++i) {
    payload[i] = Pattern(channel, ack, 0, i);
  }
  tpp_link_publish_args a = {};
  a.struct_size = sizeof a;
  a.abi_version = TPP_LINK_ABI_VERSION;
  a.payload = payload.data();
  a.payload_len = len;
  a.on_result = &Harness::OnResult;
  a.user = this;
  a.channel = channel;
  a.id = id;
  a.flags = ack != 0 ? TPP_LINK_PUB_ACK : 0u;
  const std::int32_t rc = tpp_link_publish(link_, &a, now);
  const bool bad_arg = channel < 1 || channel > 3;
  const bool listed = rc == TPP_LINK_OK || rc == TPP_LINK_E_WOULD_BLOCK ||
                      rc == TPP_LINK_E_INVALID_ARGUMENT || rc == TPP_LINK_E_NOT_OPEN ||
                      rc == TPP_LINK_E_UNKNOWN_ID || rc == TPP_LINK_E_TOO_LARGE ||
                      rc == TPP_LINK_E_NO_CODEC || rc == TPP_LINK_E_UNSUPPORTED;
  TPP_FUZZ_CHECK(listed);
  Model::Bump(rc == TPP_LINK_OK ? 3 : (rc == TPP_LINK_E_UNSUPPORTED ? 4 : 8));
  if (rc != TPP_LINK_E_UNSUPPORTED) {  // the order of section 6.7: invalid argument,
                                       // NOT_OPEN, UNKNOWN_ID, TOO_LARGE
    const bool known_id = id >= 32 && id <= 34;
    if (bad_arg) {
      TPP_FUZZ_CHECK(rc == TPP_LINK_E_INVALID_ARGUMENT);
    }
    if (!bad_arg && State() != TPP_LINK_STATE_OPEN) {
      TPP_FUZZ_CHECK(rc == TPP_LINK_E_NOT_OPEN);
    }
    if (!bad_arg && State() == TPP_LINK_STATE_OPEN && !known_id) {
      TPP_FUZZ_CHECK(rc == TPP_LINK_E_UNKNOWN_ID);
    }
    if (!bad_arg && State() == TPP_LINK_STATE_OPEN && known_id &&
        len > std::min<u32>(params.peer_message, kMaxMessage)) {
      TPP_FUZZ_CHECK(rc == TPP_LINK_E_TOO_LARGE);
    }
  }
  Drain();
}

}  // namespace tpp_fuzz
