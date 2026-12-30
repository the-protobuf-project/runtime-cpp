// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/benches/bench.h The benchmark of the Link core on a clean pair: messages
 * per second, payload megabytes per second and the time from the publish call to the
 * delivery callback, for one packet size, one message size and one mode.
 * @ingroup link_benches */
#ifndef TPP_HOST_BENCH_BENCH_H_
#define TPP_HOST_BENCH_BENCH_H_

#include <cstdint>

namespace tpp_bench {

/// One cell of the table.
struct Cell {
  /// Packet size in bytes (also the unit size and max_packet: all four transport facts
  /// are set, so no CRC trailer is added).
  std::uint32_t packet;
  /// Payload bytes of each message.
  std::uint32_t message;
  /// True for acknowledged publishes (one in flight at a time), false for best effort.
  bool acknowledged;
};

/// What one cell measured.
struct CellResult {
  /// True when every message arrived intact and, for acknowledged ones, got its result
  /// OK.
  bool ok = false;
  double msgs_per_s = 0;  ///< Messages delivered per second of wall time.
  double mb_per_s = 0;    ///< Payload megabytes (10^6 bytes) per second.
  /// Publish call to delivery callback, in microseconds: the mean.
  double mean_us = 0;
  double median_us = 0;  ///< The median, in microseconds.
  double p99_us = 0;     ///< The 99th percentile, in microseconds.
  /// Messages measured.
  std::uint32_t messages = 0;
};

/// Runs one cell: a warm-up of messages/10, then `messages` measured ones, A publishing
/// and B delivering, in a tight loop on the wall clock. @param c the cell @param messages
/// the messages measured @return what the cell measured
CellResult RunCell(const Cell& c, std::uint32_t messages);

}  // namespace tpp_bench

#endif  // TPP_HOST_BENCH_BENCH_H_
