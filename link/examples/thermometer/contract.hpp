// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/thermometer/contract.hpp
 * What the device and the app of the thermometer agree on: an id, a channel and a type
 * for each message, the names table and the limits of the link. protoc-gen-link would
 * write this from a .proto; here the payload of both messages is four bytes, copied as
 * they are, which is good for two machines of one byte order and nothing more (a real
 * payload is protobuf). Nothing in this file names a transport, an operating system or a
 * board.
 * @ingroup link_examples */
#ifndef TPP_LINK_EXAMPLES_THERMOMETER_CONTRACT_HPP_
#define TPP_LINK_EXAMPLES_THERMOMETER_CONTRACT_HPP_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

#include "tpp/link.hpp"

namespace thermometer {

/** One reading of the thermometer, in hundredths of a degree Celsius. */
struct Reading {
  std::int32_t centi_c;  ///< Hundredths of a degree Celsius.
};

/** The time between two readings, in milliseconds. */
struct Interval {
  std::uint32_t ms;  ///< Milliseconds.
};

/** The readings: published by the device on channel 1 and acknowledged by the app. */
inline constexpr tpp::link::Topic<Reading> kReading{
    .id = 32, .channel = 1, .acknowledged = true};

/** The shortest interval that the device accepts, in milliseconds. A shorter one is
 * refused with InvalidArgument, never raised to this (decided 2026-12-28, as the
 * starter's Thermometer). */
inline constexpr std::uint32_t kMinIntervalMs = 100;
/** The longest interval that the device accepts, in milliseconds. A longer one is refused
 * with InvalidArgument, never lowered to this. */
inline constexpr std::uint32_t kMaxIntervalMs = 60000;

/** The call that sets the interval: the app asks, the device answers with the interval it
 * will use, which is the one asked: kMinIntervalMs to kMaxIntervalMs, the limits
 * included. */
inline constexpr tpp::link::Method<Interval, Interval> kSetInterval{.id = 33,
                                                                    .channel = 2};

/**
 * The limits of the link of either side, the same for every transport that keeps message
 * boundaries: packets of 244 bytes at most, messages of 64. A transport whose unit is
 * larger (UDP: 1400) carries them whole; Bluetooth's default unit is 244, so no
 * configuration asks for more than any transport gives.
 */
inline constexpr tpp::link::Limits kLimits{
    .max_packet = 244, .mtu = 244, .max_message = 64};

/** The same limits for a serial line, which is a stream of bytes: they also reserve the
 * buffer of one frame. They serve the other transports too. */
inline constexpr tpp::link::Limits kLineLimits{
    .max_packet = 244, .mtu = 244, .max_message = 64, .stream = true};

/** The configuration of either side: two names, raw payloads. The nonce is the driver's,
 * so the board's on a device. */
inline constexpr tpp::link::Config kConfig{.names = {.count = 2, .digest = 0x7E31},
                                           .codecs = {tpp::link::Codec::Raw}};

/** Copies the four bytes of a value T. */
template <class T> struct FourBytes {
  static_assert(sizeof(T) == 4);
  /** Writes the four bytes; BufferTooSmall when out is shorter. */
  static tpp::link::Result<std::size_t> encode(const T& v, std::span<std::byte> out) {
    if (out.size() < sizeof v) {
      return tpp::link::Status::BufferTooSmall;
    }
    std::memcpy(out.data(), &v, sizeof v);
    return sizeof v;
  }
  /** Reads the four bytes; InvalidArgument for another size. */
  static tpp::link::Result<T> decode(std::span<const std::byte> in) {
    T v{};
    if (in.size() != sizeof v) {
      return tpp::link::Status::InvalidArgument;
    }
    std::memcpy(&v, in.data(), sizeof v);
    return v;
  }
};

}  // namespace thermometer

/** The codec of a Reading: its four bytes. */
template <>
struct tpp::link::CodecFor<thermometer::Reading>
    : thermometer::FourBytes<thermometer::Reading> {};
/** The codec of an Interval: its four bytes. */
template <>
struct tpp::link::CodecFor<thermometer::Interval>
    : thermometer::FourBytes<thermometer::Interval> {};

#endif  // TPP_LINK_EXAMPLES_THERMOMETER_CONTRACT_HPP_
