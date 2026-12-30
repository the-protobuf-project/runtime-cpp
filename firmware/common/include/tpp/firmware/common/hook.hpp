// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/common/include/tpp/firmware/common/hook.hpp hook.hpp: the two small
 * things the runner hands around: a callable kept in place, and the record that an
 * interrupt posts. No heap. @ingroup fw_common */
#ifndef TPP_FIRMWARE_HOOK_HPP_
#define TPP_FIRMWARE_HOOK_HPP_

#include <cstdint>
#include <new>
#include <type_traits>

namespace tpp::fw {

/// A small callable kept in place, no heap: trivially copyable and at most three pointers
/// big, like Link's own handlers. Called with one Arg.
template <class Arg> class Hook {
 public:
  /// An empty hook; calling it does nothing.
  constexpr Hook() = default;
  /// Keeps a copy of f, a callable taking Arg (a lambda that captures this, for example).
  /// @param f the callable
  // A lambda is passed where a hook is taken, so the constructor is implicit.
  // NOLINTBEGIN(misc-explicit-constructor,google-explicit-constructor)
  template <class F>
    requires(!std::is_same_v<F, Hook>)
  // cppcheck-suppress noExplicitConstructor
  Hook(const F& f) : fn_([](const void* s, Arg a) { (*static_cast<const F*>(s))(a); }) {
    static_assert(sizeof(F) <= sizeof store_ && std::is_trivially_copyable_v<F>,
                  "a hook is at most three pointers and trivially copyable");
    ::new (static_cast<void*>(store_)) F(f);
  }
  // NOLINTEND(misc-explicit-constructor,google-explicit-constructor)
  /// True when a callable is kept.
  explicit operator bool() const {
    return fn_ != nullptr;
  }
  /// Calls it; does nothing when empty. @param a the argument
  void operator()(Arg a) const {
    if (fn_ != nullptr) {
      fn_(store_, a);
    }
  }

 private:
  /// How to call the kept callable.
  void (*fn_)(const void*, Arg) = nullptr;
  alignas(void*) unsigned char store_[3 * sizeof(void*)]{};  ///< The kept callable.
};

/// What an interrupt or another task hands to the application: what happened and one
/// number. The top bit of what is the library's own.
struct Record {
  /// What happened; the application's own numbers (the top bit is kept for the library:
  /// kLibraryRecord).
  std::uint32_t what = 0;
  std::uint32_t value = 0;  ///< One number that goes with it.
};

/// The top bit of Record::what: the record belongs to the library (a watched pin), not to
/// the application.
inline constexpr std::uint32_t kLibraryRecord = 0x80000000u;

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_HOOK_HPP_
