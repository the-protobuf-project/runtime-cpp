// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/src/write_budget.cpp write_budget.cpp: the allowance of flash
 * writes and its note in the retained block. @ingroup fw_settings */
#include "tpp/firmware/settings/write_budget.hpp"

#include <algorithm>
#include <cstring>

namespace tpp::fw {
namespace {
/// "TPW" and the layout number 2, the start of the check value.
constexpr std::uint32_t kWritesSeed = 0x54505702u;

/// Where the note is in the retained memory of the chip; null when it has no room for it.
/// @return the place, or null
unsigned char* Place() {
  void* block = nullptr;
  std::uint32_t size = 0;
  if (tpp_hw_retained(&block, &size) != TPP_LINK_OK || block == nullptr ||
      size < kWritesOffset + sizeof(RetainedWrites)) {
    return nullptr;
  }
  return static_cast<unsigned char*>(block) + kWritesOffset;
}
/// FNV-1a over the word, from the seed. @param left the word @return the check value
std::uint32_t Check(std::uint32_t left) {
  std::uint32_t h = (2166136261u ^ kWritesSeed) * 16777619u;
  for (int i = 0; i < 4; ++i) {
    h = (h ^ ((left >> (8 * i)) & 0xFFu)) * 16777619u;
  }
  return h;
}
/// True when the start was one that no host can cause. @return true after power on or the
/// reset pin
bool StartedByHand() {
  tpp_hw_reset reason = TPP_HW_RESET_UNKNOWN;
  return tpp_hw_reset_reason(&reason) == TPP_LINK_OK &&
         (reason == TPP_HW_RESET_POWER_ON || reason == TPP_HW_RESET_PIN);
}
}  // namespace

void WriteBudget::load() {
  if (read_) {
    return;
  }
  read_ = true;
  const unsigned char* where = Place();
  if (where == nullptr) {
    left_ = StartedByHand() ? kWritesAtOnce : 0;
    return;
  }
  RetainedWrites note;
  std::memcpy(&note, where, sizeof note);
  const std::uint32_t left = note.left & 0xFFu;
  const std::uint32_t part = note.left >> 8;
  const bool good =
      note.check == Check(note.left) && left <= kWritesAtOnce && part < kWriteEveryMs;
  left_ = good ? left : kWritesAtOnce;  // no good note: the power was off, or an older
                                        // firmware ran, which wrote none or another one
  part_ = good ? part : 0;
}

void WriteBudget::store() const {
  unsigned char* where = Place();
  if (where == nullptr) {
    return;
  }
  const std::uint32_t word = left_ | part_ << 8;
  const RetainedWrites note{word, Check(word)};
  std::memcpy(where, &note, sizeof note);
}

void WriteBudget::clock(std::uint64_t now) {
  load();
  const std::uint64_t passed = timed_ && now > now_ ? now - now_ : 0;
  timed_ = true;
  now_ = now;
  if (left_ >= kWritesAtOnce || passed == 0) {
    return;
  }
  std::uint64_t more = passed / kWriteEveryMs;
  part_ += static_cast<std::uint32_t>(passed % kWriteEveryMs);
  if (part_ >= kWriteEveryMs) {
    part_ -= kWriteEveryMs, ++more;
  }
  left_ =
      static_cast<std::uint32_t>(std::min<std::uint64_t>(kWritesAtOnce, left_ + more));
  if (left_ == kWritesAtOnce) {
    part_ = 0;
  }
  store();
}

bool WriteBudget::take(std::uint32_t count) {
  load();
  if (count > left_) {
    return false;
  }
  left_ -= count;
  if (count != 0) {
    store();
  }
  return true;
}

void WriteBudget::give_back() {
  if (left_ < kWritesAtOnce) {
    ++left_;
  }
  if (left_ == kWritesAtOnce) {
    part_ = 0;
  }
  store();
}

}  // namespace tpp::fw
