// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/streams/contract.hpp
 * What the three streaming examples share: a Number (four bytes copied as they are, good
 * for two machines of one byte order and nothing more), the limits and the configuration
 * of both links, one method of each shape of spec.md section 7.7 (protoc-gen-link would
 * write the methods from a .proto), and Drive, which runs both links on a clock that the
 * program moves by hand, a millisecond at a time. Nothing in this file names an operating
 * system or a board.
 * @ingroup link_examples */
#ifndef TPP_LINK_EXAMPLES_STREAMS_CONTRACT_HPP_
#define TPP_LINK_EXAMPLES_STREAMS_CONTRACT_HPP_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "link/drivers/memory/memory.hpp"

namespace streams {

/** The one message type of the examples: an item, a request or a reply. */
struct Number {
  std::uint32_t value;  ///< The number.
};

/** Packets of 244 bytes at most, messages of 64; a window of 4 items (the default of
 * Limits::stream_window). */
inline constexpr tpp::link::Limits kLimits{
    .max_packet = 244, .mtu = 244, .max_message = 64};

/** Three names (ids 32, 33 and 34), raw payloads. */
inline constexpr tpp::link::Config kConfig{.names = {.count = 3, .digest = 0x57E4},
                                           .codecs = {tpp::link::Codec::Raw}};

/** The sum: the request is a stream of Numbers, the one reply is their sum. */
inline constexpr tpp::link::RequestStreamMethod<Number, Number> kSum{.id = 32,
                                                                     .channel = 1};

/** The count: the request says how many, the reply is a stream of the Numbers 1..n. */
inline constexpr tpp::link::ReplyStreamMethod<Number, Number> kCount{.id = 33,
                                                                     .channel = 2};

/** The double: every Number of the request stream comes back doubled in the reply stream.
 */
inline constexpr tpp::link::BothStreamsMethod<Number, Number> kDouble{.id = 34,
                                                                      .channel = 3};

/**
 * Runs both links, a millisecond at a time from now, until done() is true; done() is
 * where a program sends. False after 20 seconds of that clock. A wire in memory loses
 * nothing, so the clock is the only thing that moves.
 */
template <class F>
bool Drive(tpp::link::Connection& a, tpp::link::Connection& b, std::uint64_t& now,
           const F& done) {
  for (std::uint64_t end = now + 20000; now < end; ++now) {
    a.pump(now);
    b.pump(now);
    if (done()) {
      return true;
    }
  }
  return false;
}

}  // namespace streams

/** The codec of a Number: its four bytes. */
template <> struct tpp::link::CodecFor<streams::Number> {
  /** Writes the four bytes; BufferTooSmall when out is shorter. */
  static Result<std::size_t> encode(const streams::Number& v, std::span<std::byte> out) {
    if (out.size() < sizeof v) {
      return Status::BufferTooSmall;
    }
    std::memcpy(out.data(), &v, sizeof v);
    return sizeof v;
  }
  /** Reads the four bytes; InvalidArgument for another size. */
  static Result<streams::Number> decode(std::span<const std::byte> in) {
    streams::Number v{};
    if (in.size() != sizeof v) {
      return Status::InvalidArgument;
    }
    std::memcpy(&v, in.data(), sizeof v);
    return v;
  }
};

#endif  // TPP_LINK_EXAMPLES_STREAMS_CONTRACT_HPP_
