// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/settings/include/tpp/firmware/settings/remembered.hpp remembered.hpp:
 * one field of a product's message Remembered: a typed value that comes back after a
 * power cut. The generated base has one of these for each field, loads them all before
 * the application starts, and gives them to the owner by name. The flash, and how seldom
 * it is written, is Kept (kept.hpp); this adds the number of the shape of the type, so
 * that a value that an older or a newer firmware wrote for another type is never read as
 * this one. @ingroup fw_settings */
#ifndef TPP_FIRMWARE_REMEMBERED_HPP_
#define TPP_FIRMWARE_REMEMBERED_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "tpp/firmware/settings/kept.hpp"

namespace tpp::fw {

/// A value of type T that the device remembers. T is a number, a flag, an enum, a message
/// of nanopb without callbacks, or an array of char for a text. Call it on the runner's
/// task.
template <class T> class Remembered final {
  /// The shape, before the value.
  static constexpr std::size_t kHead = sizeof(std::uint32_t);
  static_assert(std::is_trivially_copyable_v<T> && kHead + sizeof(T) <= Store::kMaxValue,
                "a field of the message Remembered takes at most 230 bytes in memory: "
                "make its texts or lists shorter");
  using Bytes = std::array<std::byte, kHead + sizeof(T)>;  ///< What is stored.

 public:
  /// The value of this key. shape is a number that changes when the type, or a rule of
  /// it, changes: the generator makes it. @param store the store @param key the key
  /// @param shape the number of the type and its rules
  constexpr Remembered(Store& store, std::uint32_t key, std::uint32_t shape)
      : kept_(store, key), shape_(shape) {}
  /// Not copyable: an alarm points here.
  Remembered(const Remembered&) = delete;
  Remembered& operator=(const Remembered&) = delete;  ///< Not assignable.

  /// Reads the flash, once, before the application starts: the generated base calls it.
  /// Damaged bytes, another size and another shape are no value. counts is false on a
  /// device with a claim and no kept owner: what the flash has is then nobody's (follow).
  /// @param runner the runner @param counts true when the stored values count
  void load(Runner& runner, bool counts = true) {
    runner_ = &runner;
    follow(counts);
  }
  /// The claim changed (Claim::on_remembered): lets go of the value and of a write that
  /// waits. With counts the flash is read again. Without, get() is false until the next
  /// keep(), which holds in memory only: nothing goes to the flash until the device has a
  /// kept owner. @param counts true when the stored values count from now on
  void follow(bool counts) {
    if (runner_ == nullptr) {
      return;
    }
    kept_.drop(*runner_);
    counts_ = counts;
    there_ = false;
    if (!counts) {
      return;
    }
    Bytes found{};
    std::uint32_t shape = 0;
    there_ = kept_.load(found);
    std::memcpy(&shape, found.data(), kHead);
    there_ = there_ && shape == shape_;
    if (there_) {
      std::memcpy(&value_, found.data() + kHead, sizeof(T));
    }
  }
  /// Copies the value into value and says true; with none it says false and value stays
  /// as it was. It is the newest one, also while the flash waits for it. @param value
  /// receives the value @return false when there is none
  bool get(T& value) const {
    if (there_) {
      std::memcpy(&value, &value_, sizeof(T));
    }
    return there_;
  }
  /// Remembers value from now on. The flash follows by the rule of Kept: once the value
  /// stood still for 2 s, and at most once in 10 s. Before load() it does nothing.
  /// @param value the value
  void keep(const T& value) {
    if (runner_ == nullptr) {
      return;
    }
    if constexpr (std::is_array_v<T>) {  // a text: what is behind its end is no part of
                                         // it
      const void* end = std::memchr(value, 0, sizeof(T) - 1);
      const std::size_t length =
          end != nullptr ? static_cast<std::size_t>(static_cast<const char*>(end) - value)
                         : sizeof(T) - 1;
      std::memmove(&value_, &value, length);
      std::memset(&value_[length], 0, sizeof(T) - length);
    } else {
      std::memmove(&value_, &value, sizeof(T));
    }
    there_ = true;
    Bytes bytes{};
    std::memcpy(bytes.data(), &shape_, kHead);
    std::memcpy(bytes.data() + kHead, &value_, sizeof(T));
    if (counts_) {
      kept_.keep(*runner_, bytes);
    }
  }
  /// Forgets it: get() says false at once, and there is none after the next start.
  /// Written by the same rule.
  void forget() {
    if (runner_ == nullptr) {
      return;
    }
    there_ = false;
    if (counts_) {
      kept_.forget(*runner_);
    }
  }
  /// True while the newest change is not in the flash yet: a power cut now brings back
  /// what was there before it. @return true while the newest change is not in the flash
  /// yet
  bool waiting() const {
    return kept_.waiting() || (!counts_ && there_);
  }

 private:
  Kept<Bytes> kept_;          ///< The flash.
  std::uint32_t shape_;       ///< The shape of T.
  Runner* runner_ = nullptr;  ///< The runner, from load() on.
  T value_{};                 ///< The newest value.
  bool there_ = false;        ///< There is one.
  bool counts_ = true;        ///< The flash is this owner's.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_REMEMBERED_HPP_
