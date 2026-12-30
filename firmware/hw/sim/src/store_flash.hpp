// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/hw/sim/src/store_flash.hpp store_flash.hpp: the flash of the simulated store, private to store.cpp: its places, the faults a test sets, one flash step, the value of a key, the tidy-up after a power loss, the room of the library and the work of one call. @ingroup fw_hw */
#ifndef TPP_FIRMWARE_HW_SIM_SRC_STORE_FLASH_HPP_
#define TPP_FIRMWARE_HW_SIM_SRC_STORE_FLASH_HPP_

#include <cstring>

#include "tpp/hw_sim_store.hpp"

namespace tpp::fw::sim {

/// What a slot holds.
enum class Slot : std::uint8_t {
  Free,     ///< Nothing in it.
  Writing,  ///< Being written.
  Valid,    ///< Committed.
};

/// One place in the flash.
struct Place {
  Slot state = Slot::Free;                           ///< Free, being written, or committed.
  std::uint32_t key = 0;                             ///< The key.
  std::uint32_t len = 0;                             ///< The size of the value.
  std::uint32_t order = 0;                           ///< The higher of two committed places of one key is the value.
  unsigned char bytes[TPP_HW_STORE_VALUE_MAX] = {};  ///< The value.
};

constexpr std::uint32_t kNever = UINT32_MAX;  ///< No power cut is set.
constexpr std::uint32_t kPiece = 16;          ///< Bytes written in one step.

/// The flash and the faults a test set, constant-initialised.
struct Flash {
  Place place[kStoreValues + 1];      ///< The places.
  std::uint32_t order = 0;            ///< The last order given.
  std::uint32_t left = kNever;        ///< Steps until the power goes.
  bool dead = false;                  ///< The power went.
  std::uint32_t steps = 0;            ///< Steps done.
  std::int32_t refuse = TPP_LINK_OK;  ///< What every function answers.
  std::uint32_t good_calls = kNever;  ///< Calls until one fails.
  std::uint32_t bad_calls = 0;        ///< Calls that fail then.
  bool fail_done = false;             ///< The call that fails does its work first.
  bool failed = false;                ///< That call came.
  bool keep_room = true;              ///< An application cannot take the room of the library's values.
};
inline Flash g_flash;  ///< The one flash of the simulated chip.

/// Does one flash step: false when the power goes instead. @return true when the step was done
inline bool step() {
  if (g_flash.dead || g_flash.left == 0) {
    g_flash.dead = true;
    return false;
  }
  if (g_flash.left != kNever) {
    --g_flash.left;
  }
  ++g_flash.steps;
  return true;
}

/// The committed place of key with the highest order (the value), or null. @param key the key @return the place, or null
inline Place* value_of(std::uint32_t key) {
  Place* best = nullptr;
  for (Place& p : g_flash.place) {
    if (p.state == Slot::Valid && p.key == key && (best == nullptr || p.order > best->order)) {
      best = &p;
    }
  }
  return best;
}

/// Frees what an earlier power loss left behind: half-written places and old values of a key that has a newer one. False when the power goes. @return true when it is tidy
inline bool tidy() {
  for (Place& p : g_flash.place) {
    if (p.state == Slot::Free || (p.state == Slot::Valid && value_of(p.key) == &p)) {
      continue;
    }
    if (!step()) {
      return false;
    }
    p.state = Slot::Free;
  }
  return true;
}

/// The room that a new value of key must leave: that of the library's values that are not there yet, when key is an application's. @param key the key @return how many places must stay free
inline std::size_t room_for_library(std::uint32_t key) {
  if (key < TPP_HW_STORE_APP_KEY || !g_flash.keep_room) {
    return 0;
  }
  std::size_t missing = TPP_HW_STORE_LIBRARY_VALUES;
  for (std::uint32_t k = 1; k < TPP_HW_STORE_APP_KEY && missing > 0; ++k) {
    missing -= value_of(k) != nullptr ? 1u : 0u;
  }
  return missing;
}

/// The answer that comes before any work: a refusal the test set, a dead chip, or a bad key. @param key the key @return TPP_LINK_OK, or the answer
inline std::int32_t check(std::uint32_t key) {
  if (key == 0 || key > TPP_HW_STORE_KEY_MAX) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  return g_flash.dead ? TPP_LINK_E_IO : g_flash.refuse;
}

/// Does work, one call of the store, unless it is a call that a test lets fail. @param work the work @return what work gives, or TPP_LINK_E_IO
template <class F> std::int32_t call(const F& work) {
  const bool fails = g_flash.good_calls == 0;
  if (fails) {
    g_flash.good_calls = --g_flash.bad_calls == 0 ? kNever : 0;
  } else if (g_flash.good_calls != kNever) {
    --g_flash.good_calls;
  }
  g_flash.failed = g_flash.failed || fails;
  if (fails && !g_flash.fail_done) {
    return TPP_LINK_E_IO;
  }
  const std::int32_t rc = work();
  return fails ? TPP_LINK_E_IO : rc;
}

}  // namespace tpp::fw::sim

#endif  // TPP_FIRMWARE_HW_SIM_SRC_STORE_FLASH_HPP_
