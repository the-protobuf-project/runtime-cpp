// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/sim/src/store.cpp store.cpp: the simulated store: one slot more than
 * it has values. A put writes the new bytes into a free slot piece by piece, then commits
 * the slot, then frees the old one, so a power loss at any step leaves the old value or
 * the new one. Each of those is one flash step, at which a test can cut the power.
 * @ingroup fw_hw */
#include <cstring>

#include "store_flash.hpp"
#include "tpp/hw_sim_store.hpp"

namespace tpp::fw::sim {

void store_clear() {
  g_flash = Flash{};
}
void store_cut_after(std::uint32_t steps) {
  g_flash.left = steps;
}
bool store_cut() {
  return g_flash.dead;
}
void store_power_on() {
  g_flash.dead = false, g_flash.left = kNever;
}
void store_keep_room(bool on) {
  g_flash.keep_room = on;
}
std::uint32_t store_steps() {
  return g_flash.steps;
}
void store_refuse(std::int32_t code) {
  g_flash.refuse = code;
}
void store_fail_call(std::uint32_t calls, bool done, std::uint32_t times) {
  g_flash.good_calls = times != 0 ? calls : kNever;
  g_flash.bad_calls = times;
  g_flash.fail_done = done;
  g_flash.failed = false;
}
bool store_call_failed() {
  return g_flash.failed;
}
bool store_damage(std::uint32_t key, std::size_t at) {
  Place* p = value_of(key);
  if (p == nullptr || at >= p->len) {
    return false;
  }
  p->bytes[at] = static_cast<unsigned char>(p->bytes[at] ^ 0xFFu);
  return true;
}
bool store_has(std::uint32_t key) {
  return value_of(key) != nullptr;
}

}  // namespace tpp::fw::sim

using namespace tpp::fw::sim;

namespace {
/// tpp_hw_store_get, without the call that fails. @param key the key @param buffer
/// receives the value @param len the room of buffer; receives the size @return
/// TPP_LINK_OK, or an error code
int32_t get(uint32_t key, void* buffer, uint32_t* len) {
  if (buffer == nullptr || len == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  if (const int32_t rc = check(key); rc != TPP_LINK_OK) {
    return rc;
  }
  const Place* p = value_of(key);
  if (p == nullptr) {
    return TPP_LINK_E_NOT_FOUND;
  }
  const uint32_t room = *len;
  *len = p->len;
  if (p->len > room) {
    return TPP_LINK_E_BUFFER_TOO_SMALL;
  }
  std::memcpy(buffer, p->bytes, p->len);
  return TPP_LINK_OK;
}

/// tpp_hw_store_put, without the call that fails. @param key the key @param bytes the
/// value @param len its size @return TPP_LINK_OK, or an error code
int32_t put(uint32_t key, const void* bytes, uint32_t len) {
  if (bytes == nullptr || len == 0) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  if (const int32_t rc = check(key); rc != TPP_LINK_OK) {
    return rc;
  }
  if (len > TPP_HW_STORE_VALUE_MAX) {
    return TPP_LINK_E_TOO_LARGE;
  }
  if (!tidy()) {
    return TPP_LINK_E_IO;
  }
  Place* old = value_of(key);
  Place* to = nullptr;
  std::size_t used = 0;
  for (Place& p : g_flash.place) {
    if (p.state == Slot::Free) {
      to = &p;
    } else {
      ++used;
    }
  }
  if (to == nullptr || (old == nullptr && used + room_for_library(key) >= kStoreValues)) {
    return TPP_LINK_E_WOULD_BLOCK;  // the last place is for the change of a value
  }
  if (!step()) {
    return TPP_LINK_E_IO;
  }
  to->state = Slot::Writing;
  to->key = key;
  to->len = len;
  for (uint32_t at = 0; at < len; at += kPiece) {
    if (!step()) {
      return TPP_LINK_E_IO;
    }
    std::memcpy(to->bytes + at, static_cast<const unsigned char*>(bytes) + at,
                len - at < kPiece ? len - at : kPiece);
  }
  if (!step()) {
    return TPP_LINK_E_IO;
  }
  to->order = ++g_flash.order;
  to->state = Slot::Valid;  // from here on the new value counts
  if (old != nullptr) {
    if (!step()) {
      return TPP_LINK_E_IO;
    }
    old->state = Slot::Free;
  }
  return TPP_LINK_OK;
}

/// tpp_hw_store_erase, without the call that fails. @param key the key @return
/// TPP_LINK_OK, or an error code
int32_t erase(uint32_t key) {
  if (const int32_t rc = check(key); rc != TPP_LINK_OK) {
    return rc;
  }
  if (!tidy()) {
    return TPP_LINK_E_IO;  // first the older copies: else a power loss could bring one
                           // back
  }
  Place* p = value_of(key);
  if (p == nullptr) {
    return TPP_LINK_OK;
  }
  if (!step()) {
    return TPP_LINK_E_IO;
  }
  p->state = Slot::Free;
  return TPP_LINK_OK;
}

/// tpp_hw_store_next, without the call that fails. @param first the first key @param last
/// the last key @param key receives the key found
/// @return TPP_LINK_OK, or an error code
int32_t next(uint32_t first, uint32_t last, uint32_t* key) {
  if (key == nullptr || first == 0 || first > last || last > TPP_HW_STORE_KEY_MAX) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  if (const int32_t rc = check(first); rc != TPP_LINK_OK) {
    return rc;
  }
  uint32_t best = 0;
  for (const Place& p : g_flash.place) {
    if (p.state == Slot::Valid && p.key >= first && p.key <= last &&
        (best == 0 || p.key < best)) {
      best = p.key;
    }
  }
  if (best == 0) {
    return TPP_LINK_E_NOT_FOUND;
  }
  *key = best;
  return TPP_LINK_OK;
}
}  // namespace

extern "C" int32_t tpp_hw_store_get(uint32_t key, void* buffer, uint32_t* len) {
  return call([=] { return get(key, buffer, len); });
}
extern "C" int32_t tpp_hw_store_put(uint32_t key, const void* bytes, uint32_t len) {
  return call([=] { return put(key, bytes, len); });
}
extern "C" int32_t tpp_hw_store_erase(uint32_t key) {
  return call([=] { return erase(key); });
}
extern "C" int32_t tpp_hw_store_next(uint32_t first, uint32_t last, uint32_t* key) {
  return call([=] { return next(first, last, key); });
}
