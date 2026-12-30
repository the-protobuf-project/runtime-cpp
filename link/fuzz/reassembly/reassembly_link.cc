// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/fuzz/reassembly/reassembly_link.cc The link under test and its scripted peer (see reassembly_link.h): construction, callbacks, and what goes in (Send, SendWire and Advance are in reassembly_drain.cc). @ingroup link_fuzz */
#include "link/fuzz/reassembly/reassembly_link.h"

#include <algorithm>
#include <cstring>

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

constexpr std::size_t kGuard = 16;
constexpr std::uint8_t kGuardByte = 0xA5;

/** The results that the handlers return, picked by the input: mostly OK, then every refusal, then two that are not allowed. */
constexpr std::int32_t kResults[16] = {0,
                                       0,
                                       0,
                                       0,
                                       0,
                                       0,
                                       0,
                                       0,
                                       TPP_LINK_E_BUSY,
                                       TPP_LINK_E_NO_HANDLER,
                                       TPP_LINK_E_UNSUPPORTED,
                                       TPP_LINK_E_UNKNOWN_ID,
                                       77,
                                       TPP_LINK_E_WOULD_BLOCK,
                                       TPP_LINK_E_NOT_OPEN,
                                       0};

}  // namespace

/// Builds the link of p in guarded memory, with the callbacks of the harness.
Harness::Harness(const Params& p) : params(p), now(p.start) {
  static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U, 0x14BBBE7FU};
  static const std::uint8_t kCodecs[1] = {TPP_LINK_CODEC_PROTOBUF};
  std::memset(link_seq, 0xFF, sizeof link_seq);
  const bool crc = p.binding == Binding::kCrc, stream = p.binding == Binding::kStream;
  const u32 base = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED;
  cfg_.struct_size = sizeof cfg_;
  cfg_.abi_version = TPP_LINK_ABI_VERSION;
  cfg_.transport_flags = p.binding == Binding::kPlainReliable ? (base | TPP_LINK_T_RELIABLE)
                         : p.binding == Binding::kPlainLossy  ? base
                         : crc                                ? (TPP_LINK_T_BOUNDARIES | TPP_LINK_T_ORDERED)
                                                              : TPP_LINK_T_ORDERED;
  cfg_.codecs = kCodecs;
  cfg_.codecs_len = 1;
  cfg_.max_packet = 244;
  cfg_.mtu = crc ? std::max<u32>(p.mtu, 24u) : p.mtu;
  cfg_.channels = 4;
  cfg_.max_message = kMaxMessage;
  cfg_.rx_slots = 2;
  cfg_.tx_slots = 2;
  cfg_.frag_window = p.own_window;
  cfg_.reassembly_timeout_ms = p.reassembly_ms;
  cfg_.names_count = 3;
  cfg_.names_digest = kDigests[3];
  cfg_.names_prefix_digests = kDigests;
  cfg_.schema_digest = 0xBCA9AFE5U;
  cfg_.user = this;
  cfg_.on_message = &Harness::OnMessage;
  cfg_.on_request = &Harness::OnRequest;
  cfg_.on_event = &Harness::OnEvent;
  usable_ = crc ? cfg_.mtu - 4u : cfg_.mtu;
  size_ = tpp_link_state_size(&cfg_);
  TPP_FUZZ_CHECK(size_ > 0);
  cap_ = tpp_link_wire_unit_size(&cfg_);
  TPP_FUZZ_CHECK(cap_ >= (stream ? 22u : cfg_.mtu));
  mem_.assign((kGuard + size_ + kGuard + 7u) / 8u + 1u, 0u);
  auto* bytes = reinterpret_cast<std::uint8_t*>(mem_.data());
  std::memset(bytes, kGuardByte, kGuard);
  std::memset(bytes + kGuard + size_, kGuardByte, kGuard);
  if (p.dirty) {
    std::memset(bytes + kGuard, 0xCD, size_);
  }
  out_.assign(cap_ + kGuard, kGuardByte);
  TPP_FUZZ_CHECK(tpp_link_init(bytes + kGuard, size_, &cfg_, &link_) == TPP_LINK_OK && link_ != nullptr);
  std::memset(counters_, 0, sizeof counters_);
}

/// The transport comes up.
void Harness::Up() {
  TPP_FUZZ_CHECK(tpp_link_transport_up(link_, 0x11223344u, now) == TPP_LINK_OK);
}

/// Checks the guard bytes around the state block and behind the send buffer.
void Harness::CheckGuards() const {
  const auto* bytes = reinterpret_cast<const std::uint8_t*>(mem_.data());
  for (std::size_t i = 0; i < kGuard; ++i) {
    TPP_FUZZ_CHECK(bytes[i] == kGuardByte && bytes[kGuard + size_ + i] == kGuardByte);  // the state block's guards, before and after
    TPP_FUZZ_CHECK(out_[cap_ + i] == kGuardByte);                                       // and the guard behind the poll_send buffer
  }
}

/** Calls that are not allowed inside a callback (api.md section 4, rule 5) say BAD_STATE and change nothing. */
void Harness::Reenter() {
  std::uint32_t n = 7;
  std::uint8_t b[1] = {0};
  TPP_FUZZ_CHECK(tpp_link_receive(link_, b, 1, now) == TPP_LINK_E_BAD_STATE);
  TPP_FUZZ_CHECK(tpp_link_tick(link_, now) == TPP_LINK_E_BAD_STATE);
  TPP_FUZZ_CHECK(tpp_link_poll_send(link_, out_.data(), cap_, &n, now) == TPP_LINK_E_BAD_STATE);
}

/// Every delivery: reads every byte, tells the model and answers a result picked by the input.
std::int32_t Harness::Handle(unsigned channel, u32 id, unsigned ack, const std::uint8_t* payload, u32 len) {
  const std::int32_t result = kResults[(params.handler + calls_++ * 5u) & 15u];
  volatile std::uint8_t sink = 0;
  for (u32 i = 0; payload != nullptr && i < len; ++i) {
    sink = static_cast<std::uint8_t>(sink ^ payload[i]);  // every byte must be readable
  }
  model.Delivered(channel, id, ack, payload, len, result);
  Reenter();
  return result;
}

/// The message callback of the link.
std::int32_t Harness::OnMessage(void* user, const tpp_link_message* m) {
  return static_cast<Harness*>(user)->Handle(m->channel, m->id, m->acknowledged != 0 ? 1u : 0u, m->payload, m->payload_len);
}

/// The request callback of the link.
std::int32_t Harness::OnRequest(void* user, const tpp_link_request* r) {
  return static_cast<Harness*>(user)->Handle(r->channel, r->id, 1u, r->payload, r->payload_len);
}

/// The event callback of the link: a new session starts the model and the seqs again.
void Harness::OnEvent(void* user, const tpp_link_event* e) {
  auto* h = static_cast<Harness*>(user);
  if (e->code == TPP_LINK_EV_OPEN || e->code == TPP_LINK_EV_LOST) {  // a new session: the seqs of both sides start again
    h->model.NewSession();
    std::memset(h->link_seq, 0xFF, sizeof h->link_seq);
    Model::Bump(e->code == TPP_LINK_EV_LOST ? 6 : 5);
  }
  h->Reenter();
}

/// The result callback of the link: nothing to check.
void Harness::OnResult(void*, const tpp_link_result*) {}

/// The packet as the binding carries it: with the nonces, a CRC or a COBS frame.
Bytes Harness::Wrap(const Bytes& packet) {
  if (params.binding == Binding::kPlainReliable || params.binding == Binding::kPlainLossy) {
    return packet;
  }
  Bytes content = packet, prefix(8, 0);
  if (!packet.empty() && ((packet[0] >> 4) & 3u) != 0) {  // DATA and ACK: the sender's nonce, then the receiver's (section 4.3)
    for (int i = 0; i < 4; ++i) {
      prefix[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(peer_nonce >> (8 * i));
      prefix[4U + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(link_nonce >> (8 * i));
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
  for (std::size_t pos = 0; pos < wire.size() || pos == 0;) {  // a datagram is one unit; a stream is cut in pieces of 1..13 bytes
    const std::size_t take = !stream || chunk % 5 == 0 ? wire.size() : std::min<std::size_t>(1 + (chunk + pos) % 13, wire.size() - pos);
    TPP_FUZZ_CHECK(tpp_link_receive(link_, wire.data() + pos, static_cast<u32>(take), now) == TPP_LINK_OK);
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
  const bool listed = rc == TPP_LINK_OK || rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_INVALID_ARGUMENT || rc == TPP_LINK_E_NOT_OPEN ||
                      rc == TPP_LINK_E_UNKNOWN_ID || rc == TPP_LINK_E_TOO_LARGE || rc == TPP_LINK_E_NO_CODEC || rc == TPP_LINK_E_UNSUPPORTED;
  TPP_FUZZ_CHECK(listed);
  Model::Bump(rc == TPP_LINK_OK ? 3 : (rc == TPP_LINK_E_UNSUPPORTED ? 4 : 8));
  if (rc != TPP_LINK_E_UNSUPPORTED) {  // the order of section 6.7: invalid argument, NOT_OPEN, UNKNOWN_ID, TOO_LARGE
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
    if (!bad_arg && State() == TPP_LINK_STATE_OPEN && known_id && len > std::min<u32>(params.peer_message, kMaxMessage)) {
      TPP_FUZZ_CHECK(rc == TPP_LINK_E_TOO_LARGE);
    }
  }
  Drain();
}

}  // namespace tpp_fuzz
