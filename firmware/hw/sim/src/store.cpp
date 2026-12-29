/** @file firmware/hw/sim/src/store.cpp store.cpp: the simulated store: one slot more than it has values. A put writes the new bytes into a free slot piece by piece, then commits the slot, then frees
 * the old one, so a power loss at any step leaves the old value or the new one. Each of those is one flash step, at which a test can cut the power. @ingroup fw_hw */
#include <cstring>

#include "tpp/hw_sim_store.hpp"

namespace tpp::fw::sim {
namespace {

/// What a slot holds.
enum class Slot : std::uint8_t { Free, Writing, Valid };

/// One place in the flash.
struct Place {
  Slot state = Slot::Free;                          ///< Free, being written, or committed.
  std::uint32_t key = 0;                            ///< The key.
  std::uint32_t len = 0;                            ///< The size of the value.
  std::uint32_t order = 0;                          ///< The higher of two committed places of one key is the value.
  unsigned char bytes[TPP_HW_STORE_VALUE_MAX] = {};  ///< The value.
};

constexpr std::uint32_t kNever = UINT32_MAX;  ///< No power cut is set.
constexpr std::uint32_t kPiece = 16;          ///< Bytes written in one step.

/// The flash and the faults a test set, constant-initialised.
struct Flash {
  Place place[kStoreValues + 1];     ///< The places.
  std::uint32_t order = 0;           ///< The last order given.
  std::uint32_t left = kNever;       ///< Steps until the power goes.
  bool dead = false;                 ///< The power went.
  std::uint32_t steps = 0;           ///< Steps done.
  std::int32_t refuse = TPP_LINK_OK;  ///< What every function answers.
  std::uint32_t good_calls = kNever;  ///< Calls until one fails.
  std::uint32_t bad_calls = 0;        ///< Calls that fail then.
  bool fail_done = false;             ///< The call that fails does its work first.
  bool failed = false;                ///< That call came.
  bool keep_room = true;              ///< An application cannot take the room of the library's values.
};
Flash g_flash;

/// Does one flash step: false when the power goes instead.
bool step() {
  if (g_flash.dead || g_flash.left == 0) {
    g_flash.dead = true;
    return false;
  }
  if (g_flash.left != kNever) --g_flash.left;
  ++g_flash.steps;
  return true;
}

/// The committed place of key with the highest order (the value), or null.
Place* value_of(std::uint32_t key) {
  Place* best = nullptr;
  for (Place& p : g_flash.place) {
    if (p.state == Slot::Valid && p.key == key && (best == nullptr || p.order > best->order)) best = &p;
  }
  return best;
}

/// Frees what an earlier power loss left behind: half-written places and old values of a key that has a newer one. False when the power goes.
bool tidy() {
  for (Place& p : g_flash.place) {
    if (p.state == Slot::Free || (p.state == Slot::Valid && value_of(p.key) == &p)) continue;
    if (!step()) return false;
    p.state = Slot::Free;
  }
  return true;
}

/// The room that a new value of key must leave: that of the library's values that are not there yet, when key is an application's.
std::size_t room_for_library(std::uint32_t key) {
  if (key < TPP_HW_STORE_APP_KEY || !g_flash.keep_room) return 0;
  std::size_t missing = TPP_HW_STORE_LIBRARY_VALUES;
  for (std::uint32_t k = 1; k < TPP_HW_STORE_APP_KEY && missing > 0; ++k) missing -= value_of(k) != nullptr ? 1u : 0u;
  return missing;
}

/// The answer that comes before any work: a refusal the test set, a dead chip, or a bad key.
std::int32_t check(std::uint32_t key) {
  if (key == 0 || key > TPP_HW_STORE_KEY_MAX) return TPP_LINK_E_INVALID_ARGUMENT;
  return g_flash.dead ? TPP_LINK_E_IO : g_flash.refuse;
}

/// Does work, one call of the store, unless it is a call that a test lets fail.
template <class F>
std::int32_t call(const F& work) {
  const bool fails = g_flash.good_calls == 0;
  if (fails) g_flash.good_calls = --g_flash.bad_calls == 0 ? kNever : 0;
  else if (g_flash.good_calls != kNever) --g_flash.good_calls;
  g_flash.failed = g_flash.failed || fails;
  if (fails && !g_flash.fail_done) return TPP_LINK_E_IO;
  const std::int32_t rc = work();
  return fails ? TPP_LINK_E_IO : rc;
}

}  // namespace

void store_clear() { g_flash = Flash{}; }
void store_cut_after(std::uint32_t steps) { g_flash.left = steps; }
bool store_cut() { return g_flash.dead; }
void store_power_on() { g_flash.dead = false, g_flash.left = kNever; }
void store_keep_room(bool on) { g_flash.keep_room = on; }
std::uint32_t store_steps() { return g_flash.steps; }
void store_refuse(std::int32_t code) { g_flash.refuse = code; }
void store_fail_call(std::uint32_t calls, bool done, std::uint32_t times) {
  g_flash.good_calls = times != 0 ? calls : kNever;
  g_flash.bad_calls = times;
  g_flash.fail_done = done;
  g_flash.failed = false;
}
bool store_call_failed() { return g_flash.failed; }
bool store_damage(std::uint32_t key, std::size_t at) {
  Place* p = value_of(key);
  if (p == nullptr || at >= p->len) return false;
  p->bytes[at] = static_cast<unsigned char>(p->bytes[at] ^ 0xFFu);
  return true;
}
bool store_has(std::uint32_t key) { return value_of(key) != nullptr; }

}  // namespace tpp::fw::sim

using namespace tpp::fw::sim;

namespace {
/// tpp_hw_store_get, without the call that fails.
int32_t get(uint32_t key, void* buffer, uint32_t* len) {
  if (buffer == nullptr || len == nullptr) return TPP_LINK_E_INVALID_ARGUMENT;
  if (const int32_t rc = check(key); rc != TPP_LINK_OK) return rc;
  const Place* p = value_of(key);
  if (p == nullptr) return TPP_LINK_E_NOT_FOUND;
  const uint32_t room = *len;
  *len = p->len;
  if (p->len > room) return TPP_LINK_E_BUFFER_TOO_SMALL;
  std::memcpy(buffer, p->bytes, p->len);
  return TPP_LINK_OK;
}

/// tpp_hw_store_put, without the call that fails.
int32_t put(uint32_t key, const void* bytes, uint32_t len) {
  if (bytes == nullptr || len == 0) return TPP_LINK_E_INVALID_ARGUMENT;
  if (const int32_t rc = check(key); rc != TPP_LINK_OK) return rc;
  if (len > TPP_HW_STORE_VALUE_MAX) return TPP_LINK_E_TOO_LARGE;
  if (!tidy()) return TPP_LINK_E_IO;
  Place* old = value_of(key);
  Place* to = nullptr;
  std::size_t used = 0;
  for (Place& p : g_flash.place) {
    if (p.state == Slot::Free) to = &p;
    else ++used;
  }
  if (to == nullptr || (old == nullptr && used + room_for_library(key) >= kStoreValues)) return TPP_LINK_E_WOULD_BLOCK;  // the last place is for the change of a value
  if (!step()) return TPP_LINK_E_IO;
  to->state = Slot::Writing;
  to->key = key;
  to->len = len;
  for (uint32_t at = 0; at < len; at += kPiece) {
    if (!step()) return TPP_LINK_E_IO;
    std::memcpy(to->bytes + at, static_cast<const unsigned char*>(bytes) + at, len - at < kPiece ? len - at : kPiece);
  }
  if (!step()) return TPP_LINK_E_IO;
  to->order = ++g_flash.order;
  to->state = Slot::Valid;  // from here on the new value counts
  if (old != nullptr) {
    if (!step()) return TPP_LINK_E_IO;
    old->state = Slot::Free;
  }
  return TPP_LINK_OK;
}

/// tpp_hw_store_erase, without the call that fails.
int32_t erase(uint32_t key) {
  if (const int32_t rc = check(key); rc != TPP_LINK_OK) return rc;
  if (!tidy()) return TPP_LINK_E_IO;  // first the older copies: else a power loss could bring one back
  Place* p = value_of(key);
  if (p == nullptr) return TPP_LINK_OK;
  if (!step()) return TPP_LINK_E_IO;
  p->state = Slot::Free;
  return TPP_LINK_OK;
}

/// tpp_hw_store_next, without the call that fails.
int32_t next(uint32_t first, uint32_t last, uint32_t* key) {
  if (key == nullptr || first == 0 || first > last || last > TPP_HW_STORE_KEY_MAX) return TPP_LINK_E_INVALID_ARGUMENT;
  if (const int32_t rc = check(first); rc != TPP_LINK_OK) return rc;
  uint32_t best = 0;
  for (const Place& p : g_flash.place) {
    if (p.state == Slot::Valid && p.key >= first && p.key <= last && (best == 0 || p.key < best)) best = p.key;
  }
  if (best == 0) return TPP_LINK_E_NOT_FOUND;
  *key = best;
  return TPP_LINK_OK;
}
}  // namespace

extern "C" int32_t tpp_hw_store_get(uint32_t key, void* buffer, uint32_t* len) { return call([=] { return get(key, buffer, len); }); }
extern "C" int32_t tpp_hw_store_put(uint32_t key, const void* bytes, uint32_t len) { return call([=] { return put(key, bytes, len); }); }
extern "C" int32_t tpp_hw_store_erase(uint32_t key) { return call([=] { return erase(key); }); }
extern "C" int32_t tpp_hw_store_next(uint32_t first, uint32_t last, uint32_t* key) { return call([=] { return next(first, last, key); }); }
