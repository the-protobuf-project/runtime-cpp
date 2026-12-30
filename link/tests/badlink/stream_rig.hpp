// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/stream_rig.hpp The rig of the bad-link run of streaming
 * calls: the items and the three methods, a link at each end of a memory pair with its
 * sending direction spoiled by the bad link, and the numbers a run reports. The items
 * check themselves: the length and the bytes follow from the number. @ingroup link_tests
 */
#ifndef TPP_TESTS_BADLINK_STREAM_RIG_HPP_
#define TPP_TESTS_BADLINK_STREAM_RIG_HPP_

#include <cstdint>
#include <vector>

#include "link/drivers/conn/conn.hpp"
#include "link/drivers/memory/pair.h"
#include "link/tests/badlink/badlink.h"
#include "tpp/link.hpp"

namespace badstream {

using namespace tpp::link;

/// One item: its number n (1.. within its call). On the wire: n in four bytes and n % 37
/// bytes that depend on n, so a wrong length or byte is seen.
struct Item {
  std::uint32_t n = 0;  ///< The number.
};

/// What the bad link does to a unit: per mille rates of the fates and the delay range
/// (badlink.h).
struct Profile {
  const char* name;            ///< Its name in the report.
  tpp_host_bad_rates rates;    ///< Drop, repeat, reorder, delay, corrupt.
  std::uint32_t delay_max_ms;  ///< A delayed unit waits 1 to this many ms.
};

/// 1 per cent of every fate, delays up to 50 ms.
inline const Profile kMild{"mild", {10, 10, 10, 10, 10}, 50};
/// 10 per cent of every fate, delays up to 300 ms.
inline const Profile kHarsh{"harsh", {100, 100, 100, 100, 100}, 300};
/// Three units in ten reordered, nothing else.
inline const Profile kReorder{"reorder-heavy", {0, 0, 300, 0, 0}, 1};

/// The sum (request stream, one reply): id 32 on channel 1; each shape has a channel of
/// its own, so that a stream never waits for the position of another.
inline constexpr RequestStreamMethod<Item, Item> kSum{.id = 32, .channel = 1};
/// The count (one request, reply stream): id 33 on channel 2.
inline constexpr ReplyStreamMethod<Item, Item> kCount{.id = 33, .channel = 2};
/// The echo (both streams): id 34 on channel 3.
inline constexpr BothStreamsMethod<Item, Item> kBoth{.id = 34, .channel = 3};

/// A fresh non-zero nonce for each handshake of either end: a counter that the run seeds.
inline std::uint32_t& NonceState() {
  static std::uint32_t s = 1;
  return s;
}
/// The next nonce.
inline std::uint32_t NextNonce() {
  return (NonceState() = NonceState() * 1664525u + 1013904223u) | 1u;
}

/// The limits of both ends: units of up to 128 bytes, items of 4 to 40 bytes, four calls,
/// the window W of the run.
template <std::uint32_t W>
inline constexpr Limits kLimits{.max_packet = 124,
                                .mtu = 128,
                                .channels = 4,
                                .max_message = 64,
                                .rx_slots = 2,
                                .tx_slots = 2,
                                .max_calls = 4,
                                .handlers = 4,
                                .stream_window = W};

/// One end: a link, the bad link that spoils what it sends, and the pump of both. The end
/// of the pair is borrowed.
template <Limits L> class End {
 public:
  /// Builds the link over end inner of the pair and the bad link of this profile and seed
  /// on its sending side.
  End(const tpp_link_transport_ops& inner, const Profile& p, std::uint64_t seed)
      : slots_(64),
        data_(64U * 128U),
        link_(MakeConfig(), FactsOf(inner)),
        ops_(),
        transport_(ops_) {
    tpp_host_bad_config c = {};
    c.inner = inner;
    c.direction = TPP_HOST_BAD_SEND;
    c.seed = seed;
    c.rates = p.rates;
    c.delay_min_ms = 1;
    c.delay_max_ms = p.delay_max_ms;
    c.reorder_hold_ms = 20;
    c.slots = slots_.data();
    c.slot_count = 64;
    c.data = data_.data();
    c.data_len = static_cast<std::uint32_t>(data_.size());
    c.unit_max = 128;
    ok_ = tpp_host_bad_init(&bad_, &c) == TPP_LINK_OK &&
          tpp_host_bad_ops(&bad_, &ops_) == TPP_LINK_OK && link_.status().ok();
  }
  /// True when everything was set up.
  bool ok() const {
    return ok_;
  }
  /// One step at now: due units go to the pair, then the link is pumped.
  void Step(std::uint64_t now) {
    (void)tpp_host_bad_advance(&bad_, now);
    (void)link_.pump(transport_, now);
  }
  /// The link.
  Link<L>& link() {
    return link_;
  }
  /// What the bad link did.
  tpp_host_bad_counters Bad() const {
    tpp_host_bad_counters c = {};
    tpp_host_bad_stats(&bad_, &c);
    return c;
  }
  /// Units still held by the bad link.
  std::uint32_t Stored() const {
    return tpp_host_bad_stored(&bad_);
  }

 private:
  /// Three names, raw payloads, the run's nonces.
  static Config MakeConfig() {
    return Config{.names = {.count = 3, .digest = 0x5EE1},
                  .codecs = {Codec::Raw},
                  .nonce = &NextNonce};
  }
  /// The facts the inner end states.
  static Facts FactsOf(const tpp_link_transport_ops& o) {
    return {.mtu = o.mtu,
            .boundaries = (o.flags & TPP_LINK_T_BOUNDARIES) != 0,
            .integrity = (o.flags & TPP_LINK_T_INTEGRITY) != 0,
            .ordered = (o.flags & TPP_LINK_T_ORDERED) != 0,
            .reliable = (o.flags & TPP_LINK_T_RELIABLE) != 0};
  }
  std::vector<tpp_host_bad_slot> slots_;  ///< The slots of the bad link.
  std::vector<std::uint8_t> data_;        ///< Their bytes.
  tpp_host_bad bad_ = {};                 ///< The bad link.
  Link<L> link_;                          ///< The link.
  tpp_link_transport_ops ops_;            ///< The wrapped operations.
  OpsTransport transport_;                ///< The transport of the pump.
  bool ok_ = false;                       ///< Set up.
};

}  // namespace badstream

/// The codec of an Item: n in four bytes (little endian), then n % 37 bytes of (n * 7 +
/// i) & 0xFF.
template <> struct tpp::link::CodecFor<badstream::Item> {
  /// Writes the item; BufferTooSmall when out is shorter.
  static Result<std::size_t> encode(const badstream::Item& v, std::span<std::byte> out) {
    const std::size_t size = 4 + v.n % 37;
    if (out.size() < size) {
      return Status::BufferTooSmall;
    }
    for (unsigned i = 0; i < 4; ++i) {
      out[i] = static_cast<std::byte>(v.n >> (8 * i));
    }
    for (std::size_t i = 4; i < size; ++i) {
      out[i] = static_cast<std::byte>((v.n * 7 + i) & 0xFF);
    }
    return size;
  }
  /// Reads an item; InvalidArgument when the length or a byte does not follow from n.
  static Result<badstream::Item> decode(std::span<const std::byte> in) {
    if (in.size() < 4) {
      return Status::InvalidArgument;
    }
    badstream::Item v;
    for (unsigned i = 0; i < 4; ++i) {
      v.n |= static_cast<std::uint32_t>(in[i]) << (8 * i);
    }
    if (in.size() != 4 + v.n % 37) {
      return Status::InvalidArgument;
    }
    for (std::size_t i = 4; i < in.size(); ++i) {
      if (in[i] != static_cast<std::byte>((v.n * 7 + i) & 0xFF)) {
        return Status::InvalidArgument;
      }
    }
    return v;
  }
};

#endif  // TPP_TESTS_BADLINK_STREAM_RIG_HPP_
