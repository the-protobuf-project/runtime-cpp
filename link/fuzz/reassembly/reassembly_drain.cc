// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_drain.cc A step: what goes in (Send, SendWire,
 * Advance), what the link sends, and the checks after every step (see reassembly_link.h).
 * @ingroup link_fuzz */
#include <cstring>

#include "link/fuzz/reassembly/reassembly_link.h"

namespace tpp_fuzz {
namespace {

using u32 = std::uint32_t;

/** More units than one drain can honestly return: 2 transmit slots of a 256-byte message
 * in 20-byte packets, ACKs, HELLO, SETUP. */
constexpr unsigned kMaxUnits = 128;

}  // namespace

/** Unwraps one unit of the link (checking the framing and the CRC trailer it added),
 * reads the packet and records what it is. */
void Harness::Take(const std::uint8_t* unit, u32 n, DrainInfo* info) {
  const bool crc = params.binding == Binding::kCrc,
             stream = params.binding == Binding::kStream;
  Bytes packet(unit, unit + n);
  Trace("link->", unit, n);
  if (stream) {  // [00] COBS(packet, CRC) 00: no zero inside, the delimiter last
    const std::size_t from = packet.size() > 1 && packet[0] == 0 ? 1 : 0;
    TPP_FUZZ_CHECK(packet.size() > from + 1 && packet.back() == 0);
    const Bytes frame(packet.begin() + static_cast<std::ptrdiff_t>(from),
                      packet.end() - 1);
    for (const std::uint8_t b : frame) {
      TPP_FUZZ_CHECK(b != 0);
    }
    TPP_FUZZ_CHECK(CobsDecode(frame, &packet) &&
                   CobsEncode(packet) == frame);  // a canonical frame
  }
  if (crc || stream) {
    TPP_FUZZ_CHECK(packet.size() >= 5);
    const Bytes body(packet.begin(), packet.end() - 4);
    const unsigned type = (body[0] >> 4) & 3u;
    Bytes prefix(8, 0);
    for (int i = 0; type != 0 && i < 4;
         ++i) {  // the sender's nonce (the link's), then the receiver's (the peer's)
      prefix[static_cast<std::size_t>(i)] =
          static_cast<std::uint8_t>(link_nonce >> (8 * i));
      prefix[4U + static_cast<std::size_t>(i)] =
          static_cast<std::uint8_t>(peer_nonce >> (8 * i));
    }
    u32 got = 0;
    for (int i = 0; i < 4; ++i) {
      got |= u32{packet[packet.size() - 4 + static_cast<std::size_t>(i)]} << (8 * i);
    }
    if (type == 0 || !uncertain) {
      TPP_FUZZ_CHECK(got == Crc32(body, Crc32(prefix)));
    }
    packet = body;
  }
  TPP_FUZZ_CHECK(packet.size() >= 3 &&
                 packet.size() <= usable_);  // never more than the unit
  Out o;
  TPP_FUZZ_CHECK(ParseOut(packet, &o));
  ++info->units;
  if (o.type == 0) {
    ++info->hellos;
    link_nonce = o.nonce;
  } else if (o.type == 2) {
    ++info->acks;
    if (o.progress == 0) {
      TPP_FUZZ_CHECK(o.status <= 7);  // 8..15 are never sent
      model.FinalAck(o.channel, o.seq, o.status);
    } else {
      TPP_FUZZ_CHECK(
          o.offset <=
          kMaxMessage);  // only a slot that holds a message of at most max_message
    }
  } else {
    ++info->data;
    TPP_FUZZ_CHECK(o.channel < 4 && o.kind <= (o.channel == 0 ? 2u : 3u));
    link_seq[o.channel][o.ack] = static_cast<int>(o.seq);
  }
}

/// Takes one unit that the link sends, if it has one.
void Harness::PollOne() {
  u32 n = 12345;
  DrainInfo info;
  TPP_FUZZ_CHECK(tpp_link_poll_send(link_, out_.data(), cap_, &n, now) == TPP_LINK_OK);
  TPP_FUZZ_CHECK(n <= cap_);
  if (n != 0) {
    Take(out_.data(), n, &info);
  }
}

/// Takes every unit that the link sends until it has none; what they held.
DrainInfo Harness::Drain() {
  DrainInfo info;
  for (;;) {
    u32 n = 12345;
    TPP_FUZZ_CHECK(tpp_link_poll_send(link_, out_.data(), cap_, &n, now) == TPP_LINK_OK);
    TPP_FUZZ_CHECK(n <= cap_);  // never more than the unit size
    if (n == 0) {
      break;
    }
    Take(out_.data(), n, &info);
    TPP_FUZZ_CHECK(info.units <= kMaxUnits);  // no long loop for one receive
  }
  TPP_FUZZ_CHECK(info.hellos <= 1 &&
                 info.acks <= 9);  // one HELLO may be pending; two ACKs per channel and
                                   // the answer for an absent one
  return info;
}

/// Checks the guards, that no counter went down, that the next deadline is not in the
/// past by more than dt, and the state.
void Harness::Check(std::uint64_t dt) {
  CheckGuards();
  tpp_link_counters c = {};
  c.struct_size = sizeof c;
  c.abi_version = TPP_LINK_ABI_VERSION;
  if (tpp_link_get_counters(link_, &c) == TPP_LINK_OK) {
    u32 now_counters[38];
    static_assert(sizeof c == sizeof now_counters, "counters are 38 words");
    std::memcpy(now_counters, &c, sizeof c);
    for (int i = 2; i < 38; ++i) {
      TPP_FUZZ_CHECK(now_counters[i] >= counters_[i]);  // counters only grow
    }
    std::memcpy(counters_, now_counters, sizeof counters_);
  }
  const std::uint64_t deadline = tpp_link_next_deadline(link_);
  TPP_FUZZ_CHECK(deadline == TPP_LINK_NO_DEADLINE ||
                 deadline + dt >= now);  // not in the past by more than the step
  TPP_FUZZ_CHECK(State() <= TPP_LINK_STATE_OPEN);
}

/// Checks once more and deinits the link.
void Harness::Finish() {
  Check(0);
  TPP_FUZZ_CHECK(tpp_link_deinit(link_) == TPP_LINK_OK);
  CheckGuards();
}

/// Feeds packet to the link in pieces of chunk and drains it, checking the deliveries
/// against context; what was sent back.
DrainInfo Harness::Send(const Bytes& packet, unsigned chunk, const Context& context,
                        bool one_packet) {
  model.Begin(context);
  Receive(Wrap(packet), chunk);
  const DrainInfo info = Drain();
  model.End();
  TPP_FUZZ_CHECK(!one_packet ||
                 info.acks <=
                     1);  // one received packet marks at most one ACK (section 5.3)
  return info;
}

/// Feeds wire as it is, in pieces of chunk, and drains the link; what was sent back.
DrainInfo Harness::SendWire(const Bytes& wire, unsigned chunk) {
  model.Begin(Context());
  Receive(wire, chunk);
  const DrainInfo info = Drain();
  model.End();
  return info;
}

/// Moves the clock dt on, ticks the link and drains it; what was sent back.
DrainInfo Harness::Advance(std::uint64_t dt) {
  now += dt;
  const std::int32_t rc = tpp_link_tick(link_, now);
  TPP_FUZZ_CHECK(rc == TPP_LINK_OK);
  return Drain();
}

}  // namespace tpp_fuzz
