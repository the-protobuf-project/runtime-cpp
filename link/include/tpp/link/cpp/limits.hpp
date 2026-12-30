// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/limits.hpp
 * Limits: the compile-time sizes of one link (api.md section 5.1). Link<Limits>
 * (link.hpp) sizes its storage from them (sizes.hpp).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_LIMITS_HPP_
#define TPP_LINK_CPP_LIMITS_HPP_

#include <cstdint>

#include "tpp/link/core/options.h"

namespace tpp::link {

/**
 * The sizes of one link, fixed at compile time (a structural class, so it is a template
 * argument of Link). All fields are the values of tpp_link_config and have no zero
 * default here: write the number. Link<Limits> sizes its storage from them (see
 * sizes.hpp).
 */
struct Limits {
  /// Largest packet this side receives, 20..65535 (advertised in HELLO).
  std::uint32_t max_packet = 244;
  /// Largest transport unit the link will be given, 20..65535; Facts::mtu must not exceed
  /// it.
  std::uint32_t mtu = 20;
  std::uint32_t channels = 4;  ///< Channels 0..channels-1, 1..16.
  /// Largest payload received and sent, 1..65535; also the size of each slot.
  std::uint32_t max_message = 1024;
  std::uint32_t rx_slots = 2;  ///< Reassembly slots, 1..255.
  std::uint32_t tx_slots = 2;  ///< Transmit slots, 1..255.
  /// Entries of each call table (calls issued, calls served), 1..255.
  std::uint32_t max_calls = 4;
  /// Entries of the handler table (on, serve and retire), 0..255.
  std::uint32_t handlers = 8;
  /// True reserves the frame buffer of a byte-stream transport (Facts::boundaries false).
  bool stream = false;
  /// Bytes of the encode buffer, 0 = max_message. A payload that does not encode into it
  /// is TooLarge.
  std::uint32_t scratch = 0;
  /// The window W of streaming calls (spec.md section 7.7), 0..15; above
  /// TPP_LINK_STREAM_WINDOW_MAX it is that; 0 turns streaming off.
  std::uint32_t stream_window = 4;
  /**
   * Replies that the layer keeps for the core, 0..255, cut to max_calls (park_count). A
   * reply that the core refuses with WouldBlock (the channel's position holds this side's
   * own acknowledged message, spec.md 6.7) is stored whole in one of these entries and
   * sent at the next Ev::CanSend, oldest first on a channel: Reply::ok then answers Ok
   * ("taken; sent unless the call ends first") and the handler has nothing to keep. Each
   * entry costs park_slot_bytes (sizes.hpp): 12 bytes and the largest payload that can be
   * refused, which is min(scratch, max_message) rounded up to 4. With no entry free a
   * reply is WouldBlock as before. 0 turns the feature off: every WouldBlock reaches the
   * handler, which answers Busy or keeps the Reply itself.
   */
  std::uint32_t parked = 1;
  /**
   * True makes the link protected (spec.md section 10): it reserves the buffer that a
   * SEALED packet is opened into, max_packet - 21 bytes (sec_scratch_bytes), and
   * Config::security must be set. It needs a build with --//link:security=true: in
   * another build a link with this limit does not compile. False (the default) costs
   * nothing.
   */
  bool secure = false;
  /** The window the link asks for: stream_window cut to TPP_LINK_STREAM_WINDOW_MAX, which
   * is 0 in a build without streaming (TPP_LINK_STREAMING 0). @return the window the link
   * asks for */
  constexpr std::uint32_t window() const {
    return stream_window < TPP_LINK_STREAM_WINDOW_MAX ? stream_window
                                                      : TPP_LINK_STREAM_WINDOW_MAX;
  }
  /** The entries for parked replies the link has: parked cut to max_calls, because no
   * more calls than that can be served at once. @return the entries for parked replies
   * the link has */
  constexpr std::uint32_t park_count() const {
    return parked < max_calls ? parked : max_calls;
  }
  /** True when every field is in the range the C core accepts. @return true when every
   * field is in the range the C core accepts */
  constexpr bool valid() const {
    return max_packet >= 20 && max_packet <= 65535 && mtu >= 20 && mtu <= 65535 &&
           channels >= 1 && channels <= 16 && max_message >= 1 && max_message <= 65535 &&
           rx_slots >= 1 && rx_slots <= 255 && tx_slots >= 1 && tx_slots <= 255 &&
           max_calls >= 1 && max_calls <= 255 && handlers <= 255 && scratch <= 65535 &&
           parked <= 255;
  }
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_LIMITS_HPP_
