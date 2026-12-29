// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/adapters/nanopb/include/tpp/link/nanopb.hpp
 * The CodecFor<Msg> of a message that nanopb's generator wrote, for C++20: encode and decode over pb_encode and pb_decode, through the two functions of
 * nanopb.h. Optional, and outside the core and the generated code (README.md of this folder: how a build gets nanopb, and the size rule).
 *
 * One line for each message, at global scope; the aliases of the message types (acme::thermo::v1::Reading) are the application's:
 *   TPP_LINK_NANOPB_CODEC_FOR(acme_thermo_v1_Reading, acme_thermo_v1_Reading, acme::thermo::v1::link::kReadingMaxSize);
 * No heap, no exceptions, no callback fields. The encoder writes at most MaxSize bytes (the generated bound): a message outside the bounds of the
 * proto is BufferTooSmall. The decoder starts from a zeroed Msg and gives InvalidArgument for bad bytes.
 * @ingroup link_nanopb */
#ifndef TPP_LINK_NANOPB_HPP_
#define TPP_LINK_NANOPB_HPP_

#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

#include <pb.h>

#include "tpp/link/cpp/codec.hpp"
#include "tpp/link/nanopb.h"

namespace tpp::link::nanopb {

/** The MaxSize of a codec whose bound is not given: the encoder is limited by the buffer only. */
inline constexpr std::size_t kUnbounded = std::numeric_limits<std::size_t>::max();

/**
 * The CodecFor<Msg> of a nanopb message: Fields is TYPE_fields, MaxSize the generated bound (kUnbounded: none), also the static kMaxSize.
 * Derive from it, or use TPP_LINK_NANOPB_CODEC_FOR. It checks nothing at compile time: TPP_LINK_NANOPB_CHECK does (TYPE_size >= MaxSize).
 */
template <class Msg, const pb_msgdesc_t* Fields, std::size_t MaxSize = kUnbounded>
struct Codec {
  /** The generated bound of the encoded size, in bytes; kUnbounded when none was given. */
  static constexpr std::size_t kMaxSize = MaxSize;

  /** The size written into out (at most min(out.size(), MaxSize)); BufferTooSmall when it does not fit, else InvalidArgument for a message nanopb cannot encode. @param v the message @param out receives the bytes @return the size written, or the error as above */
  static Result<std::size_t> encode(const Msg& v, std::span<std::byte> out) {
    constexpr std::uint32_t kMax = std::numeric_limits<std::uint32_t>::max();
    const auto cap = static_cast<std::uint32_t>(out.size() < kMax ? out.size() : kMax);
    const auto bound = static_cast<std::uint32_t>(MaxSize < kMax ? MaxSize : kMax);
    std::uint32_t n = 0;
    const auto rc = tpp_link_nanopb_encode(Fields, &v, reinterpret_cast<std::uint8_t*>(out.data()), cap, bound, &n);
    if (rc != TPP_LINK_OK) return Status::from_c(rc);
    return static_cast<std::size_t>(n);
  }

  /** The message decoded from in; InvalidArgument for bytes that are not one (a cut varint, a length past the end, a string or a count above its array). @param in the bytes @return the message, or the error as above */
  static Result<Msg> decode(std::span<const std::byte> in) {
    constexpr std::uint32_t kMax = std::numeric_limits<std::uint32_t>::max();
    Msg m{};
    if (in.size() > kMax) return Status(Status::InvalidArgument);
    const auto rc = tpp_link_nanopb_decode(Fields, sizeof(Msg), reinterpret_cast<const std::uint8_t*>(in.data()), static_cast<std::uint32_t>(in.size()), &m);
    if (rc != TPP_LINK_OK) return Status::from_c(rc);
    return m;
  }
};

}  // namespace tpp::link::nanopb

/**
 * Specialises tpp::link::CodecFor<MSG> with a nanopb codec of the nanopb message TYPE (MSG is TYPE or an alias of it) and checks TYPE_size >= MAX_SIZE.
 * Write it at global scope, with a semicolon.
 */
#define TPP_LINK_NANOPB_CODEC_FOR(MSG, TYPE, MAX_SIZE)                                                                          \
  /** The compile-time check of the message. */                                                                                \
  TPP_LINK_NANOPB_CHECK(TYPE, MAX_SIZE);                                                                                        \
  template <>                                                                                                                  \
  struct tpp::link::CodecFor<MSG> : tpp::link::nanopb::Codec<MSG, TYPE##_fields, (MAX_SIZE)> {}

#endif  // TPP_LINK_NANOPB_HPP_
