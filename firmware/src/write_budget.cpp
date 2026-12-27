// write_budget.cpp: the allowance of flash writes and its note in the retained block.
#include "tpp/firmware/write_budget.hpp"

#include <algorithm>
#include <cstring>

namespace tpp::fw {
namespace {
constexpr std::uint32_t kWritesSeed = 0x54505701u;  ///< "TPW" and the layout number 1, the start of the check value.

/// Where the note is in the retained memory of the chip; null when it has no room for it.
unsigned char* Place() {
  void* block = nullptr;
  std::uint32_t size = 0;
  if (tpp_hw_retained(&block, &size) != TPP_LINK_OK || block == nullptr || size < kWritesOffset + sizeof(RetainedWrites)) return nullptr;
  return static_cast<unsigned char*>(block) + kWritesOffset;
}
/// FNV-1a over the count, from the seed.
std::uint32_t Check(std::uint32_t left) {
  std::uint32_t h = (2166136261u ^ kWritesSeed) * 16777619u;
  for (int i = 0; i < 4; ++i) h = (h ^ ((left >> (8 * i)) & 0xFFu)) * 16777619u;
  return h;
}
/// True when the start was one that no host can cause.
bool StartedByHand() {
  tpp_hw_reset reason = TPP_HW_RESET_UNKNOWN;
  return tpp_hw_reset_reason(&reason) == TPP_LINK_OK && (reason == TPP_HW_RESET_POWER_ON || reason == TPP_HW_RESET_PIN);
}
}  // namespace

void WriteBudget::load() {
  if (read_) return;
  read_ = true;
  const unsigned char* where = Place();
  if (where == nullptr) {
    left_ = StartedByHand() ? kWritesAtOnce : 0;
    return;
  }
  RetainedWrites note;
  std::memcpy(&note, where, sizeof note);
  const bool good = note.check == Check(note.left) && note.left <= kWritesAtOnce;
  left_ = good ? note.left : kWritesAtOnce;  // no good note: the power was off, or an older firmware ran, which wrote none
}

void WriteBudget::store() const {
  unsigned char* where = Place();
  if (where == nullptr) return;
  const RetainedWrites note{left_, Check(left_)};
  std::memcpy(where, &note, sizeof note);
}

void WriteBudget::clock(std::uint64_t now) {
  load();
  if (!timed_ || left_ >= kWritesAtOnce || now < now_) since_ = now;
  timed_ = true;
  now_ = now;
  const std::uint64_t more = (now - since_) / kWriteEveryMs;
  if (more == 0) return;
  since_ += more * kWriteEveryMs;
  left_ = static_cast<std::uint32_t>(std::min<std::uint64_t>(kWritesAtOnce, left_ + more));
  store();
}

bool WriteBudget::take(std::uint32_t count) {
  load();
  if (count > left_) return false;
  left_ -= count;
  if (count != 0) store();
  return true;
}

}  // namespace tpp::fw
