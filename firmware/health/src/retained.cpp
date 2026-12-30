// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/health/src/retained.cpp retained.cpp: the check value of the retained
 * block and the crash loop rule over it. @ingroup fw_health */
#include "tpp/firmware/health/retained.hpp"

#include <cstring>

namespace tpp::fw {
namespace {
/// The retained memory of the chip, if it has enough of it for the block. @param where
/// receives the place @return true when there is enough
bool Memory(void*& where) {
  std::uint32_t size = 0;
  where = nullptr;
  return tpp_hw_retained(&where, &size) == TPP_LINK_OK && where != nullptr &&
         size >= sizeof(RetainedBlock);
}
}  // namespace

std::uint32_t RetainedCheck(const RetainedBlock& block) {
  RetainedBlock c;
  std::memcpy(&c, &block, sizeof c);
  c.check = 0;
  std::uint32_t h = 2166136261u;
  const auto* p = reinterpret_cast<const unsigned char*>(&c);
  for (std::size_t i = 0; i < sizeof c; ++i) {
    h = (h ^ p[i]) * 16777619u;
  }
  return h;
}

bool RetainedValid(const RetainedBlock& block) {
  return block.magic == kRetainedMagic && block.check == RetainedCheck(block);
}

bool CrashLoop::load(RetainedBlock& out) const {
  void* where = nullptr;
  out = RetainedBlock{};
  if (!Memory(where)) {
    return false;
  }
  RetainedBlock b;
  std::memcpy(&b, where, sizeof b);
  if (!RetainedValid(b)) {
    return false;
  }
  out = b;
  return true;
}

bool CrashLoop::store(RetainedBlock& block) const {
  void* where = nullptr;
  if (!Memory(where)) {
    return false;
  }
  block.magic = kRetainedMagic;
  block.check = RetainedCheck(block);
  std::memcpy(where, &block, sizeof block);
  return true;
}

BootInfo CrashLoop::boot(tpp_hw_reset reason) {
  RetainedBlock b;
  const bool good = load(b);
  BootInfo info;
  info.reason = reason;
  info.fresh = !good || reason == TPP_HW_RESET_POWER_ON || reason == TPP_HW_RESET_PIN;
  if (info.fresh) {
    b = RetainedBlock{};
  }
  b.boots += 1;
  const bool crash = reason == TPP_HW_RESET_WATCHDOG || reason == TPP_HW_RESET_CRASH ||
                     reason == TPP_HW_RESET_BROWNOUT;
  if (crash && b.crashes < 0xFFFFu) {
    b.crashes += 1;
  }
  b.last_reason = static_cast<std::uint8_t>(reason);
  b.last_life = static_cast<std::uint8_t>(Life::Boot);
  if (!store(b)) {
    info.fresh = true;
  }
  info.crashes = b.crashes;
  info.boots = b.boots;
  info.loop = b.crashes >= kCrashLimit;
  return info;
}

void CrashLoop::healthy() {
  RetainedBlock b;
  if (load(b) && b.crashes != 0) {
    b.crashes = 0;
    store(b);
  }
}

void CrashLoop::allow_one_more() {
  RetainedBlock b;
  if (!load(b)) {
    return;
  }
  b.crashes = static_cast<std::uint16_t>(kCrashLimit - 1);
  store(b);
}

void CrashLoop::note(Life state) {
  RetainedBlock b;
  if (!load(b)) {
    return;
  }
  b.last_life = static_cast<std::uint8_t>(state);
  store(b);
}

}  // namespace tpp::fw
