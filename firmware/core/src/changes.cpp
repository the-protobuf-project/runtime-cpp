// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/core/src/changes.cpp changes.cpp: the hold and the gap of the changes
 * of one resource (changes.hpp). @ingroup fw_core */
#include "tpp/firmware/core/changes.hpp"

#include <algorithm>
#include <cstdint>

namespace tpp::fw {

link::Result<Changes> Changes::make(std::uint32_t hold_ms, std::uint32_t gap_ms) {
  if (gap_ms == 0) {
    return link::Status::InvalidArgument;
  }
  return Changes(hold_ms, gap_ms);
}

void Changes::mark(unsigned field, std::uint64_t now) {
  if (field >= 32 || gap_ == 0) {
    return;
  }
  if (held_ == 0) {
    first_ = now;
  }
  held_ |= FieldSet{1} << field;
}

std::uint64_t Changes::next() const {
  if (held_ == 0) {
    return UINT64_MAX;
  }
  const std::uint64_t after_hold = first_ + hold_;
  return any_sent_ ? std::max(after_hold, sent_ + gap_) : after_hold;
}

FieldSet Changes::take(std::uint64_t now) {
  if (held_ == 0 || now < next()) {
    return 0;
  }
  const FieldSet out = held_;
  held_ = 0;
  sent_ = now;
  any_sent_ = true;
  return out;
}

void Changes::drop() {
  held_ = 0;
}

}  // namespace tpp::fw
