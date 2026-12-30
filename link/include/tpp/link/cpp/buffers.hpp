// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/buffers.hpp LinkBuffers: the addresses of the storage that Link<Limits> owns, and their sizes, as LinkBase::start takes them
 * (LinkBase::Buffers). @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BUFFERS_HPP_
#define TPP_LINK_CPP_BUFFERS_HPP_

#include <cstddef>
#include <cstdint>

#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/stream_table.hpp"

namespace tpp::link {

/** The addresses of the storage that Link<Limits> owns, and their sizes. */
struct LinkBuffers {  // NOLINT(clang-analyzer-optin.performance.Padding): each address beside its size
  /** @{ */ void* state;
  std::uint32_t state_n; /**< The state block, aligned to TPP_LINK_ALIGN. */ /** @} */
  /** @{ */ Entry* table;
  std::uint32_t table_n; /**< The handler table. */ /** @} */
  /** @{ */ Pending* pend;
  std::uint32_t pend_n; /**< The table of results awaited. */ /** @} */
  std::byte* scratch;                                         ///< The encode buffer.
  std::uint32_t scratch_n;                                    ///< Its size, in bytes.
  std::byte* rx;                                              ///< The receive buffer of pump.
  std::uint32_t rx_n;                                         ///< Its size, in bytes.
  std::byte* tx;                                              ///< The unit buffer of pump.
  std::uint32_t tx_n;                                         ///< Its size, in bytes.
  StreamSlot* streams;                                        ///< The slots of streaming calls (none when the link does not stream).
  std::uint32_t streams_n;                                    ///< How many.
  /** @{ */ void* parked;
  std::uint32_t parked_n; /**< The entries of parked replies, ParkSlots<parked_n, park_bytes> (none when Limits::parked is 0). */ /** @} */
  /** @{ */ std::byte* sec;
  std::uint32_t sec_n; /**< The buffer SEALED packets are opened into (none unless Limits::secure). */ /** @} */
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BUFFERS_HPP_
