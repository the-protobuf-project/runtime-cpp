// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/parts/src/wiring.cpp wiring.cpp: lookup and check of the wiring table.
 * @ingroup fw_parts */
#include "tpp/firmware/parts/wiring.hpp"

#include <cstring>

namespace tpp::fw {

const Wire* FindWire(std::span<const Wire> wiring, const char* name) {
  if (name == nullptr) {
    return nullptr;
  }
  for (const Wire& w : wiring) {
    if (w.part != nullptr && std::strcmp(w.part, name) == 0) {
      // An element of the caller's span, not a local.
      // cppcheck-suppress returnDanglingLifetime
      return &w;
    }
  }
  return nullptr;
}

bool WiringValid(std::span<const Wire> wiring) {
  for (std::size_t i = 0; i < wiring.size(); ++i) {
    const Wire& w = wiring[i];
    if (w.part == nullptr || w.part[0] == '\0') {
      return false;
    }
    if (w.role == Role::Output && w.safe > 1) {
      return false;
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (wiring[j].pin == w.pin) {
        return false;
      }
    }
  }
  return true;
}

}  // namespace tpp::fw
