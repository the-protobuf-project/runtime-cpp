// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/include/tpp/firmware/core/changes.hpp changes.hpp: the changes of
 * the bound fields of a resource, held so that they go out as one event
 * (the-protobuf-project/firmware#70): a bouncing input sends one event, and the events of
 * one resource have a ceiling on their rate. Generated publishers own one each; time is
 * always a parameter. @ingroup fw_core */
#ifndef TPP_FIRMWARE_CHANGES_HPP_
#define TPP_FIRMWARE_CHANGES_HPP_

#include <cstdint>

#include "tpp/link.hpp"  // Status and Result of Link

namespace tpp::fw {

/// The changed fields of one resource, one bit per field (bit i: field i), at most 32.
using FieldSet = std::uint32_t;

/// The changes of one resource, held until they can be sent. The first change opens a
/// hold: every field that changes before it ends goes in the same event, which is due
/// when the hold ends, and never sooner than a gap after the event before it. So an event
/// is at most a hold, or a gap, late. No heap.
class Changes {
 public:
  /// Makes the changes of one resource. @param hold_ms how long a change waits for the
  /// changes that follow it @param gap_ms the least time between two events, the ceiling
  /// on their rate; not 0 @return the changes, or InvalidArgument when gap_ms is 0
  static link::Result<Changes> make(std::uint32_t hold_ms, std::uint32_t gap_ms);

  /// Changes that hold nothing and never send: what Result needs; make() makes real ones.
  Changes() = default;

  /// Field field changed at now; a field beyond 31 is ignored. @param field the number of
  /// the field (its bit) @param now the time now, in ms
  void mark(unsigned field, std::uint64_t now);

  /// When the held changes are due (UINT64_MAX: none held). @return the time, in ms
  [[nodiscard]] std::uint64_t next() const;

  /// The changes to send now, which are then no longer held; 0 when none is due at now.
  /// @param now the time now, in ms @return the changed fields
  FieldSet take(std::uint64_t now);

  /// Forgets the held changes, without counting an event: the link came up, and the
  /// snapshot of every field (firmware#74) says more than they would.
  void drop();

  /// The fields held now. @return the changed fields
  [[nodiscard]] FieldSet held() const {
    return held_;
  }

 private:
  /// Changes of that hold and gap. @param hold_ms the hold @param gap_ms the gap
  Changes(std::uint32_t hold_ms, std::uint32_t gap_ms) : hold_(hold_ms), gap_(gap_ms) {}

  std::uint32_t hold_ = 0;  ///< How long a change waits, in ms.
  std::uint32_t gap_ = 0;   ///< The least time between two events, in ms; 0: never sends.
  FieldSet held_ = 0;       ///< The fields changed since the last event.
  std::uint64_t first_ = 0;  ///< When the first of them changed.
  std::uint64_t sent_ = 0;   ///< When the last event was taken.
  bool any_sent_ = false;    ///< Whether an event was taken yet.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_CHANGES_HPP_
