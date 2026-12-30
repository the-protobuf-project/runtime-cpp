// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/status.hpp
 * Status, Rpc and Result<T>: how the C++ layer reports every outcome, in place of exceptions (api.md section 5.1).
 * A Status is the int32_t result code of the C core (TPP_LINK_OK, TPP_LINK_E_*); WOULD_BLOCK is an ordinary Status.
 * An Rpc is the final status of a call or an acknowledged publish (TPP_LINK_STATUS_*, 0..16 as in google.rpc.Code).
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_STATUS_HPP_
#define TPP_LINK_CPP_STATUS_HPP_

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "tpp/link.h"

namespace tpp::link {

/** A result code of the C core. Explicitly true when Ok; compare with Status::Code values, for example st == Status::WouldBlock. */
class Status {
 public:
  /** The codes; the values are those of TPP_LINK_OK and TPP_LINK_E_*. */
  enum Code : std::int32_t {                        // NOLINT(performance-enum-size): the width of the C ABI
    Ok = TPP_LINK_OK,                               ///< Done (as a handler result: accepted).
    WouldBlock = TPP_LINK_E_WOULD_BLOCK,            ///< No free slot or entry, or an acknowledged message in flight; retry after Ev::CanSend.
    InvalidArgument = TPP_LINK_E_INVALID_ARGUMENT,  ///< Bad length, channel, flag, deadline or limits.
    BufferTooSmall = TPP_LINK_E_BUFFER_TOO_SMALL,   ///< A buffer or a table (state block, wire buffer, handler table) is too small.
    AbiMismatch = TPP_LINK_E_ABI_MISMATCH,          ///< Another major ABI version.
    BadState = TPP_LINK_E_BAD_STATE,                ///< Not allowed now: inside a callback, or wrong state.
    NotOpen = TPP_LINK_E_NOT_OPEN,                  ///< The session is not OPEN.
    UnknownId = TPP_LINK_E_UNKNOWN_ID,              ///< Id not usable: above the agreed count, reserved, retired.
    TooLarge = TPP_LINK_E_TOO_LARGE,                ///< The encoded payload is above max_message or the peer's limit.
    NoCodec = TPP_LINK_E_NO_CODEC,                  ///< No codec in common with the peer.
    NotFound = TPP_LINK_E_NOT_FOUND,                ///< No such call.
    Busy = TPP_LINK_E_BUSY,                         ///< As a handler result: refused now; the peer may send it again.
    NoHandler = TPP_LINK_E_NO_HANDLER,              ///< As a handler result: nobody handles this id.
    /// As a handler result: kind or feature not supported; from a factory: a fact or unit size the transport lacks.
    Unsupported = TPP_LINK_E_UNSUPPORTED,
    Io = TPP_LINK_E_IO,  ///< From a factory: the operating system refused to open the transport.
  };

  /** Ok. */
  constexpr Status() = default;
  /** From a code; implicit, so that a handler can return Status::Busy. @param c the code */
  constexpr Status(Code c) : v_(c) {}  // NOLINT(misc-explicit-constructor): implicit on purpose
  /** From the int32_t of a C call; any value is kept as it is. @param rc the result of a C call @return the status of that value */
  static constexpr Status from_c(std::int32_t rc) {
    return Status(rc, 0);
  }
  /** True when the call did its job. @return true when the call did its job */
  constexpr bool ok() const {
    return v_ == 0;
  }
  /** True when the call did its job: if (link.publish(...)). @return true when ok() */
  explicit constexpr operator bool() const {
    return v_ == 0;
  }
  /** The int32_t of the C contract: 0 or a negative TPP_LINK_E_* value. @return 0 or a negative TPP_LINK_E_* value */
  constexpr std::int32_t value() const {
    return v_;
  }
  /** Equality of the codes. */
  friend constexpr bool operator==(Status a, Status b) {
    return a.v_ == b.v_;
  }
  /** The name of the code, "Unknown" for a value this version does not know. @return the name of the code, "Unknown" for a value this version does not know */
  constexpr const char* name() const {
    switch (v_) {
      case Ok:
        return "Ok";
      case WouldBlock:
        return "WouldBlock";
      case InvalidArgument:
        return "InvalidArgument";
      case BufferTooSmall:
        return "BufferTooSmall";
      case AbiMismatch:
        return "AbiMismatch";
      case BadState:
        return "BadState";
      case NotOpen:
        return "NotOpen";
      case UnknownId:
        return "UnknownId";
      case TooLarge:
        return "TooLarge";
      case NoCodec:
        return "NoCodec";
      case NotFound:
        return "NotFound";
      case Busy:
        return "Busy";
      case NoHandler:
        return "NoHandler";
      case Unsupported:
        return "Unsupported";
      case Io:
        return "Io";
      default:
        return "Unknown";
    }
  }

 private:
  /** The raw value. @param v the code */
  constexpr Status(std::int32_t v, int) : v_(v) {}
  /** The code. */
  std::int32_t v_ = 0;
};

/** The final status of a call or an acknowledged publish (TPP_LINK_STATUS_*; a callee's own reply may carry any value 0..16). */
enum class Rpc : std::uint32_t {                             // NOLINT(performance-enum-size): the width of the C ABI
  Ok = 0,                                                    ///< Accepted, or replied with status 0.
  Cancelled = TPP_LINK_STATUS_CANCELLED,                     ///< The caller cancelled.
  Unknown = TPP_LINK_STATUS_UNKNOWN,                         ///< A reply carried a reserved status.
  InvalidArgument = TPP_LINK_STATUS_INVALID_ARGUMENT,        ///< The peer found the message too large or malformed.
  DeadlineExceeded = TPP_LINK_STATUS_DEADLINE_EXCEEDED,      ///< No reply before the deadline.
  NotFound = TPP_LINK_STATUS_NOT_FOUND,                      ///< The callee's answer: what was asked for does not exist.
  PermissionDenied = TPP_LINK_STATUS_PERMISSION_DENIED,      ///< The callee's answer: the caller may not do this.
  ResourceExhausted = TPP_LINK_STATUS_RESOURCE_EXHAUSTED,    ///< The peer stayed BUSY.
  FailedPrecondition = TPP_LINK_STATUS_FAILED_PRECONDITION,  ///< The peer answered NOT_OPEN.
  OutOfRange = TPP_LINK_STATUS_OUT_OF_RANGE,                 ///< The callee's answer: a value past the valid range.
  Unimplemented = TPP_LINK_STATUS_UNIMPLEMENTED,             ///< The peer has no handler, or does not know the id.
  Internal = TPP_LINK_STATUS_INTERNAL,                       ///< A reserved final status, or a reply this side could not decode.
  Unavailable = TPP_LINK_STATUS_UNAVAILABLE,                 ///< The session was lost or closed.
  Unauthenticated = TPP_LINK_STATUS_UNAUTHENTICATED,         ///< The callee's answer: the caller is not known to it.
};

/** The longest reason of a failure, in bytes (TPP_LINK_MAX_REASON). */
inline constexpr std::size_t kMaxReason = TPP_LINK_MAX_REASON;

/** A value of type T, or a Status that is not Ok. T must be default constructible. Explicitly true when it holds a value. */
template <class T> class Result {
  static_assert(std::is_default_constructible_v<T>, "Result<T> needs a default constructible T");

 public:
  /** Holds v. @param v the value */
  constexpr Result(T v) : v_(std::move(v)) {}  // NOLINT(misc-explicit-constructor): implicit on purpose
  /** Holds an error; an Ok status is stored as InvalidArgument, since there is no value. @param err the error */
  constexpr Result(Status err) : s_(err.ok() ? Status(Status::InvalidArgument) : err) {}  // NOLINT(misc-explicit-constructor): implicit on purpose
  /** Holds an error given as a code (an exact match, so that a code never converts to an integral T). @param c the code */
  constexpr Result(Status::Code c) : Result(Status(c)) {}  // NOLINT(misc-explicit-constructor): implicit on purpose
  /** True when a value is held. @return true when a value is held */
  explicit constexpr operator bool() const {
    return s_.ok();
  }
  /** True when a value is held. @return true when a value is held */
  constexpr bool ok() const {
    return s_.ok();
  }
  /** Ok when a value is held, else the error. @return Status::Ok, or the error as above */
  constexpr Status status() const {
    return s_;
  }
  /** The value; only when ok(). @return the value */
  constexpr T& value() & {
    return v_;
  }
  /** The value; only when ok(). @return the value */
  constexpr const T& value() const& {
    return v_;
  }
  /** The value, moved out; only when ok(). @return the value */
  constexpr T&& value() && {
    return std::move(v_);
  }
  /** The value; only when ok(). @return the value */
  constexpr const T& operator*() const& {
    return v_;
  }
  /** The value if held, else alt. @param alt the value when none is held @return the value if held, else alt */
  constexpr T value_or(T alt) const {
    return s_.ok() ? v_ : alt;
  }

 private:
  /** Ok, or why there is no value. */
  Status s_{};
  /** The value; default constructed when s_ is an error. */
  T v_{};
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_STATUS_HPP_
