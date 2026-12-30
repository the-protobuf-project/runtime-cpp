// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/src/log_ring.cpp log_ring.cpp: the ring of log lines.
 * @ingroup fw_health */
#include "tpp/firmware/health/log_ring.hpp"

#include "tpp/firmware/health/kept_log.hpp"

namespace tpp::fw {

void LogRing::put(const LogEntry& entry) {
  if (entry.level > level_ || level_ == LogLevel::Off) {
    return;
  }
  last_ = last_ == kLastSequence ? 1 : last_ + 1;
  lines_[head_] = entry;
  lines_[head_].sequence = last_;
  head_ = (head_ + 1) % kLines;
  if (count_ < kLines) {
    ++count_;
  }
  if (kept_ != nullptr) {
    kept_->keep(entry);
  }
}

const LogEntry* LogRing::after(std::uint32_t sequence) const {
  if (count_ == 0) {
    return nullptr;
  }
  std::uint32_t newer = count_;  // how many lines are newer than the given one
  if (sequence >= 1 && sequence <= kLastSequence) {
    // The numbers go round from kLastSequence to 1, so the distance does too: a number
    // above the newest is a long way back.
    const std::uint32_t distance =
        last_ >= sequence ? last_ - sequence : last_ + (kLastSequence - sequence);
    newer = distance < count_ ? distance : count_;
  }
  return newer == 0 ? nullptr : &lines_[(head_ + kLines - newer) % kLines];
}

std::size_t LogRing::Print(const LogEntry& entry, std::span<char> out) {
  if (out.empty()) {
    return 0;
  }
  std::size_t n = 0;
  const auto say = [&](char c) {
    if (n + 1 < out.size()) {
      out[n++] = c;
    }
  };
  for (const char* p = entry.text; *p != '\0'; ++p) {
    say(*p);
  }
  if (entry.has_value) {
    say(' ');
    char digits[10];  // of a number of 32 bits, last digit first
    std::size_t k = 0;
    std::uint32_t v = entry.value < 0 ? 0u - static_cast<std::uint32_t>(entry.value)
                                      : static_cast<std::uint32_t>(entry.value);
    do {
      digits[k++] = static_cast<char>('0' + v % 10u);
      v /= 10u;
    } while (v != 0);
    if (entry.value < 0) {
      say('-');
    }
    while (k > 0) {
      say(digits[--k]);
    }
  }
  out[n] = '\0';
  return n;
}

}  // namespace tpp::fw
