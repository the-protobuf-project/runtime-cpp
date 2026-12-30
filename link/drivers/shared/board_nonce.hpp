// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/board_nonce.hpp
 * The nonce source of the board for the C++ factories (udp.hpp, serial.hpp, memory.hpp):
 * TPP_BOARD_NONCE of the board's board.h, with the type of detail::Make's fallback. A
 * board whose TPP_BOARD_NONCE is NULL gives no fallback. The conn layer never names it.
 * @ingroup link_shared */
#ifndef TPP_LINK_DRIVERS_SHARED_BOARD_NONCE_HPP_
#define TPP_LINK_DRIVERS_SHARED_BOARD_NONCE_HPP_

#include <cstdint>

#include "board.h"

namespace tpp::link::detail {

/** The board's source (TPP_BOARD_NONCE), as a function with no argument; only called when
 * the board has one. @return the board's source (TPP_BOARD_NONCE), as a function with no
 * argument */
inline std::uint32_t BoardNonceValue() {
  std::uint32_t (*source)(void*) = TPP_BOARD_NONCE;
  return source == nullptr ? 0U : source(nullptr);
}

/** The default nonce source of a driver whose Config gives none: BoardNonceValue, or null
 * when the board has no real source. */
inline constexpr std::uint32_t (*BoardNonce)() = []() constexpr -> std::uint32_t (*)() {
  std::uint32_t (*source)(void*) = TPP_BOARD_NONCE;
  return source == nullptr ? nullptr : &BoardNonceValue;
}();

}  // namespace tpp::link::detail

#endif  // TPP_LINK_DRIVERS_SHARED_BOARD_NONCE_HPP_
