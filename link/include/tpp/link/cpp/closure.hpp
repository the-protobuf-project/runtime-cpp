/**
 * @file closure.hpp
 * Closure: a fixed-size store for a trivially copyable callable (a lambda that captures a few pointers, or a function pointer), and the
 * fixed table entries built from it (api.md section 5.1: no std::function, no heap; the size is checked at compile time).
 */
#ifndef TPP_LINK_CPP_CLOSURE_HPP_
#define TPP_LINK_CPP_CLOSURE_HPP_

#include <cstddef>
#include <cstdint>
#include <new>
#include <span>
#include <type_traits>

#include "tpp/link.h"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** The link without its storage (base.hpp). */
class LinkBase;

/** The bytes a stored callable may take: four pointers (a lambda with up to four reference captures). */
inline constexpr std::size_t kClosureBytes = 4 * sizeof(void*);

/** A callable of type F that Closure can hold: small, pointer aligned, trivially copyable and destructible. */
template <class F>
concept Storable = sizeof(F) <= kClosureBytes && alignof(F) <= alignof(void*) && std::is_trivially_copyable_v<F> &&
                   std::is_trivially_destructible_v<F>;

/** Storage for one callable. The type is known to the function pointer kept next to it, never to the Closure. */
class Closure {
 public:
  /** Copies f in. */
  template <Storable F>
  void store(const F& f) {
    ::new (static_cast<void*>(bytes_)) F(f);
  }
  /** The callable stored as an F; F must be the type given to store. */
  template <Storable F>
  const F& as() const {
    return *std::launder(reinterpret_cast<const F*>(bytes_));
  }

 private:
  /** The bytes. */
  alignas(void*) std::byte bytes_[kClosureBytes]{};
};

/** What a handler is given: the payload (valid until it returns) and, for a served call, the call id. */
struct In {
  std::span<const std::byte> payload;  ///< The payload bytes.
  std::uint32_t call_id = 0;           ///< The call id of a served call, else 0.
};

/** A handler thunk: decodes the payload and runs the stored callable; its result is the ACK status. */
using HandlerFn = Status (*)(LinkBase&, const Closure&, const In&);
/** A result thunk: runs the stored callable with the final result of a call, an acknowledged publish or a ping. */
using ResultFn = void (*)(const Closure&, const tpp_link_result&);
/** An event thunk: runs the stored callable. */
using EventFn = void (*)(const Closure&, const Event&);

/** What a handler table entry holds. */
enum class Kind : std::uint8_t {
  Free,     ///< Unused.
  Topic,    ///< A handler of publishes (on).
  Method,   ///< A handler of calls (serve).
  Retired,  ///< The id is retired: a local mark (spec.md section 9.3).
};

/** One entry of the handler table. */
struct Entry {
  std::uint32_t id = 0;        ///< The message id.
  Kind kind = Kind::Free;      ///< What it is.
  HandlerFn fn = nullptr;      ///< The thunk, null unless Topic or Method.
  Closure data{};              ///< The callable.
};

/** One result awaited: a call, an acknowledged publish or a ping. user of the C call points at it. */
struct Pending {
  LinkBase* owner = nullptr;   ///< The link it belongs to.
  ResultFn fn = nullptr;       ///< The thunk.
  Closure data{};              ///< The callable.
  std::uint32_t call_id = 0;   ///< The call id, 0 for a publish or a ping.
  bool used = false;           ///< True from the call until the result (or a cancel).
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_CLOSURE_HPP_
