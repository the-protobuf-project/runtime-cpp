// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/device_config.hpp The numbers of the device of the
 * starter in C++ (device.hpp, which includes this file): the ring, the bounds of the
 * interval, and the Limits and the Config of its link. @ingroup link_examples */
#ifndef STARTER_CPP_DEVICE_CONFIG_HPP_
#define STARTER_CPP_DEVICE_CONFIG_HPP_

#include <cstdint>

#include "link.table.hpp"
#include "payload.hpp"
#include "tpp/link.hpp"

namespace starter {

/// The generated service Thermometer, its table and descriptors.
namespace tl = acme::thermo::v1::link;

/// How many readings the ring keeps, and the most that a replay may ask for (the bound of
/// ReplayReadingsRequest.count).
inline constexpr std::uint32_t kRing = 60;
/// The shortest interval, in ms (the lower bound of ConfigureReportingRequest.interval);
/// a shorter one is refused with InvalidArgument, never raised to this.
inline constexpr std::uint64_t kMinIntervalMs = 100;
/// The longest interval, in ms; a longer one is refused with InvalidArgument.
inline constexpr std::uint64_t kMaxIntervalMs = 60000;
/// The interval at the start, in ms.
inline constexpr std::uint64_t kDefaultIntervalMs = 500;
/// How soon to come back while a publish waits for room (the replay does not wait on a
/// timer: see Step::Ready in OnReplay).
inline constexpr std::uint64_t kSlackMs = 20;
/// The packet and unit size of the link (244 is what a Bluetooth link carries).
inline constexpr std::uint32_t kUnit = 244;

/// The sizes of the link of the starter: the table's channels, message size and handlers,
/// a stream window of 2, and two kept replies (a unary reply and the end of a stream can
/// wait together: 44 bytes more).
inline constexpr tpp::link::Limits kLimits{.max_packet = kUnit,
                                           .mtu = kUnit,
                                           .channels = link_table::kChannelsNeeded,
                                           .max_message = link_table::kMaxMessage,
                                           .rx_slots = 2,
                                           .tx_slots = 2,
                                           .max_calls = 4,
                                           .handlers = link_table::kHandlersNeeded,
                                           .stream_window = 2,
                                           .parked = 2};
static_assert(link_table::Fits(kLimits) && tl::Thermometer::Fits(kLimits),
              "the limits hold the table and the service");

/// The Config of the link: the numbers of the table unit and the protobuf codec.
inline constexpr tpp::link::Config kConfig{.names = link_table::kNames,
                                           .schema_digest = link_table::kSchemaDigest,
                                           .codecs = {tpp::link::Codec::Protobuf}};

}  // namespace starter

#endif  // STARTER_CPP_DEVICE_CONFIG_HPP_
