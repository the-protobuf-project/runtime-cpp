// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/codec.hpp
 * CodecFor<T> and its concepts (api.md section 5.1). Generated code instantiates exactly
 * this; hand-written code specialises CodecFor: template <> struct
 * tpp::link::CodecFor<Reading> { static Result<std::size_t> encode(const Reading&,
 * std::span<std::byte> out);   // the encoded size, or an error static Result<Reading>
 * decode(std::span<const std::byte> in);
 *   };
 * encode reports BufferTooSmall when out is too small (the link then answers TooLarge);
 * decode reports InvalidArgument for bad bytes.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_CODEC_HPP_
#define TPP_LINK_CPP_CODEC_HPP_

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

#include "tpp/link/cpp/status.hpp"

namespace tpp::link {

/** The codec of T; declared, never defined here: the application (or generated code)
 * specialises it. */
template <class T> struct CodecFor;

/** T can be encoded: CodecFor<T>::encode(const T&, std::span<std::byte>) ->
 * Result<std::size_t>. */
template <class T>
concept Encodable = requires(const T& v, std::span<std::byte> out) {
  { CodecFor<T>::encode(v, out) } -> std::same_as<Result<std::size_t>>;
};

/** T can be decoded: CodecFor<T>::decode(std::span<const std::byte>) -> Result<T>; T is
 * default constructible. */
template <class T>
concept Decodable =
    std::default_initializable<T> && requires(std::span<const std::byte> in) {
      { CodecFor<T>::decode(in) } -> std::same_as<Result<T>>;
    };

/** T can be encoded and decoded. */
template <class T>
concept HasCodec = Encodable<T> && Decodable<T>;

/** The bytes of a C buffer as a span (empty for a null pointer or a zero length).
 * @param p the buffer, or null @param n its length in bytes @return the bytes of a C
 * buffer as a span (empty for a null pointer or a zero length) */
inline std::span<const std::byte> as_bytes_of(const std::uint8_t* p, std::uint32_t n) {
  return p == nullptr
             ? std::span<const std::byte>{}
             : std::span<const std::byte>{reinterpret_cast<const std::byte*>(p), n};
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_CODEC_HPP_
