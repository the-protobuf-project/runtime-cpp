// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/include/tpp/firmware/settings/kept.hpp kept.hpp: a value that
 * a device remembers when its power is cut: the last colour of a lamp, the last speed of
 * a fan. A finger on a slider changes it many times a second and a flash wears out with
 * each write, so it is written once it has stood still, and never often.
 * @ingroup fw_settings */
#ifndef TPP_FIRMWARE_KEPT_HPP_
#define TPP_FIRMWARE_KEPT_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>

#include "tpp/firmware/core/runner.hpp"
#include "tpp/firmware/store/store.hpp"

namespace tpp::fw {

/// The bytes of a kept value and the time of their next write. Use Kept<T>.
class KeptBytes {
 public:
  /// How long a value stands still before it is written.
  static constexpr std::uint32_t kStillMs = 2000;
  /// The shortest time between two writes, whatever a host sends.
  static constexpr std::uint32_t kApartMs = 10000;
  /// Not copyable: an alarm points here.
  KeptBytes(const KeptBytes&) = delete;
  KeptBytes& operator=(const KeptBytes&) = delete;  ///< Not assignable.

  /// Forgets the value: after the next start there is none. Written by the same rule.
  /// @param runner the runner of the flash writes
  void forget(Runner& runner);
  /// Lets go of the value and of a write that waits, and leaves the flash alone: somebody
  /// else erased it, or it does not count any more. @param runner the runner of the flash
  /// writes
  void drop(Runner& runner);
  /// True while the newest change is not in the flash yet: a power loss now brings back
  /// the value before it. @return true while the newest change is not in the flash yet
  bool waiting() const {
    return waiting_;
  }

 protected:
  /// A value under key, an application's own number (kFirstAppKey or more), in bytes,
  /// which must live as long as this. @param store the store @param key the key,
  /// kFirstAppKey or more @param bytes the bytes of the value, which must live as long as
  /// this
  constexpr KeptBytes(Store& store, std::uint32_t key, std::span<std::byte> bytes)
      : store_(store), key_(key), bytes_(bytes) {}
  /// Not deleted through this type.
  ~KeptBytes() = default;
  /// Reads the value from the flash into the bytes; false when there is none of this
  /// size. @return false when there is no value of this size
  bool read();
  /// Takes a new value, as long as the bytes. The value of now again changes nothing.
  /// @param runner the runner of the flash writes @param value the new value, as long as
  /// the bytes
  void take(Runner& runner, std::span<const std::byte> value);

 private:
  /// Sets the alarm of the next write. @param runner the runner of the flash writes
  void later(Runner& runner);
  /// Writes, or sets the alarm again when the flash refuses. @param runner the runner of
  /// the flash writes
  void write(Runner& runner);

  Store& store_;                ///< The store of the program.
  std::uint32_t key_;           ///< The key.
  std::span<std::byte> bytes_;  ///< The newest value.
  bool there_ = false;          ///< There is a value.
  bool waiting_ = false;        ///< It is not in the flash yet.
  std::uint64_t free_at_ = 0;   ///< When the next write is allowed.
  AlarmId alarm_ = 0;           ///< The next write, or 0.
};

/// A value of type T that comes back after a power cut. Call it on the runner's task. A
/// restart within kStillMs, or kApartMs after a write, brings back the value before.
template <class T> class Kept final : public KeptBytes {
  static_assert(std::is_trivially_copyable_v<T> && sizeof(T) <= Store::kMaxValue,
                "plain bytes that fit a value of the store");

 public:
  /// A value under key, an application's own number: kFirstAppKey or more. @param store
  /// the store @param key the key, kFirstAppKey or more
  constexpr Kept(Store& store, std::uint32_t key) : KeptBytes(store, key, room_) {}
  /// Reads what was kept, in started(). False when there is nothing: value then stays as
  /// it was. Check the range before use: an older program may have written it.
  /// @param value receives the value @return false when nothing was kept
  bool load(T& value) {
    if (!read()) {
      return false;
    }
    std::memcpy(&value, room_.data(), sizeof(T));
    return true;
  }
  /// Keeps this value from now on. @param runner the runner of the flash writes
  /// @param value the value
  void keep(Runner& runner, const T& value) {
    take(runner, std::as_bytes(std::span<const T, 1>(&value, 1)));
  }

 private:
  std::array<std::byte, sizeof(T)> room_{};  ///< The bytes.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_KEPT_HPP_
