// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/src/counts.cpp counts.cpp: the fault counters in the retained
 * block. @ingroup fw_health */
#include "tpp/firmware/health/counts.hpp"

#include <cstring>

namespace tpp::fw {
namespace {
/// Where the counters are in the retained memory of the chip; null when it has no room
/// for them. @return the place, or null
unsigned char* Place() {
  void* block = nullptr;
  std::uint32_t size = 0;
  if (tpp_hw_retained(&block, &size) != TPP_LINK_OK || block == nullptr ||
      size < kCountsOffset + sizeof(RetainedCounts)) {
    return nullptr;
  }
  return static_cast<unsigned char*>(block) + kCountsOffset;
}
/// FNV-1a over every byte, with the check field counted as zero. @param counts the
/// counters @return the check value
std::uint32_t Check(RetainedCounts counts) {
  counts.check = 0;
  std::uint32_t h = 2166136261u;
  const auto* p = reinterpret_cast<const unsigned char*>(&counts);
  for (std::size_t i = 0; i < sizeof counts; ++i) {
    h = (h ^ p[i]) * 16777619u;
  }
  return h;
}
/// Adds one, up to the largest value. @param counter the counter
void Add(std::uint16_t& counter) {
  if (counter < 0xFFFFu) {
    counter = static_cast<std::uint16_t>(counter + 1);
  }
}
}  // namespace

void CountBook::boot(const BootInfo& info) {
  counts_ = RetainedCounts{};
  const unsigned char* where = Place();
  if (where != nullptr && !info.fresh) {
    RetainedCounts kept;
    std::memcpy(&kept, where, sizeof kept);
    if (kept.magic == kCountsMagic && kept.check == Check(kept)) {
      counts_ = kept;
    }
  }
  Add(counts_.restarts[static_cast<unsigned>(info.reason) & 7u]);
  store();
}

void CountBook::link_lost() {
  Add(counts_.link_losses);
  store();
}

void CountBook::store() {
  unsigned char* where = Place();
  if (where == nullptr) {
    return;
  }
  counts_.magic = kCountsMagic;
  counts_.check = Check(counts_);
  std::memcpy(where, &counts_, sizeof counts_);
}

}  // namespace tpp::fw
