// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/sizes.hpp
 * The compile-time sizes of Link<Limits> (api.md sections 4 and 5.1). state_bytes is the
 * arithmetic of the C core's tpp_link_cfg_block_size, written with the core's own
 * TPP_LINK_STATE_BYTES; Link checks it against tpp_link_state_size at init. The bytes of
 * a whole link are link_bytes in link.hpp: the formula is documented there and checked by
 * static_assert.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_SIZES_HPP_
#define TPP_LINK_CPP_SIZES_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/link/core/state_size.h"
#include "tpp/link/cpp/parked.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** Rounds n up to a multiple of a. @param n the size @param a the multiple @return n
 * rounded up to a multiple of a */
constexpr std::size_t round_up(std::size_t n, std::size_t a) {
  return (n + a - 1) / a * a;
}

/** Fmax of spec.md section 4.4: the longest COBS frame of n content bytes, n +
 * ceil(n/254). @param n the content bytes @return the longest COBS frame of n content
 * bytes */
constexpr std::size_t cobs_fmax(std::size_t n) {
  return n + (n + 253) / 254;
}

/**
 * The bytes of the state block: TPP_LINK_STATE_BYTES(channels, rx, tx, calls) (the fixed
 part and the arrays), the two 64-byte
 * channel 0 buffers, (rx_slots + tx_slots) * max_message, and, with Limits::stream, the
 frame buffer Fmax(max_packet + 4).
 * Not rounded: Link rounds the storage up to TPP_LINK_ALIGN.
 @param l the limits of the link @return the bytes of the state block */
constexpr std::size_t state_bytes(const Limits& l) {
  return TPP_LINK_STATE_BYTES(l.channels, l.rx_slots, l.tx_slots, l.max_calls) +
         2u * TPP_LINK_CH0_BYTES +
         static_cast<std::size_t>(l.rx_slots + l.tx_slots) * l.max_message +
         (l.stream ? cobs_fmax(l.max_packet + 4u) : 0u);
}

/** The bytes of the encode buffer: Limits::scratch, or max_message when that is 0.
 * @param l the limits of the link @return the bytes of the encode buffer */
constexpr std::size_t scratch_bytes(const Limits& l) {
  return l.scratch != 0 ? l.scratch : l.max_message;
}

/** The bytes of the receive buffer of pump: the largest packet and its CRC trailer.
 * @param l the limits of the link @return the bytes of the receive buffer of pump */
constexpr std::size_t rx_bytes(const Limits& l) {
  return static_cast<std::size_t>(l.max_packet) + 4u;
}

/** The bytes of the unit buffer of pump (tpp_link_wire_unit_size): the mtu, or 1 +
 * Fmax(mtu + 4) + 1 on a stream. @param l the limits of the link @return the bytes of the
 * unit buffer of pump (tpp_link_wire_unit_size) */
constexpr std::size_t tx_bytes(const Limits& l) {
  return l.stream ? 2u + cobs_fmax(l.mtu + 4u) : l.mtu;
}

/** The bytes of the buffer that a SEALED packet is opened into (Limits::secure,
 * docs/security.md section 4): max_packet - 21; none when the link is not protected or
 * the build has no security. @param l the limits of the link @return the bytes of the
 * buffer that a SEALED packet is opened into (Limits::secure, docs/security.md section 4)
 */
constexpr std::size_t sec_scratch_bytes(const Limits& l) {
  return (TPP_LINK_SECURITY != 0 && l.secure && l.max_packet > 21u) ? l.max_packet - 21u
                                                                    : 0u;
}

/** N bytes of storage; none (and no byte) for N = 0. */
template <std::size_t N> struct SecBytes {
  std::byte v[N]{};  ///< The bytes.
  /// The first. @return the first byte of the storage
  std::byte* data() {
    return v;
  }
};

/** No bytes: an empty member, which takes no bytes in a Link. */
template <> struct SecBytes<0> {
  /// None. @return null
  std::byte* data() {
    return nullptr;
  }
};

/** The slots of streaming calls (stream_table.hpp): one for each call that can be open,
 * in each of the two tables, when the link streams (a window above 0 in a build with
 * streaming), else none. @param l the limits of the link @return the slots of streaming
 * calls (stream_table.hpp) */
constexpr std::size_t stream_slots(const Limits& l) {
  return l.window() != 0 ? 2u * l.max_calls : 0u;
}

/**
 * The payload bytes of each parked reply (Limits::parked): min(scratch, max_message). The
 least that is always enough: a reply is parked only after the core
 * answered WouldBlock, and the core checks the size against its slot (max_message) first
 and answers TooLarge, and the payload was encoded into the
 * encode buffer (scratch) before that, so a reply that is parked is at most the smaller
 of the two.
 @param l the limits of the link @return the payload bytes of each parked reply
 (Limits::parked) */
constexpr std::size_t park_bytes(const Limits& l) {
  return scratch_bytes(l) < l.max_message ? scratch_bytes(l) : l.max_message;
}

/** The bytes of each entry for parked replies: the 12-byte header and park_bytes, rounded
 * up to 4. Link<L> has L.park_count() of them. @param l the limits of the link @return
 * the bytes of each entry for parked replies */
constexpr std::size_t park_slot_bytes(const Limits& l) {
  return park_stride(park_bytes(l));
}

/** The entries of the table of results awaited: one per call that can be open and one per
 * acknowledged publish in flight. @param l the limits of the link @return the entries of
 * the table of results awaited */
constexpr std::size_t pending_count(const Limits& l) {
  return static_cast<std::size_t>(l.max_calls) + l.tx_slots;
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_SIZES_HPP_
