// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/cpp/base_state.hpp
 * LinkState: the fields of LinkBase (base.hpp) and the accessors that only read them. LinkBase inherits it privately and names the accessors in its own
 * public part, so they are called on a link as before.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_BASE_STATE_HPP_
#define TPP_LINK_CPP_BASE_STATE_HPP_

#include <cstdint>

#include "tpp/link.h"
#include "tpp/link/cpp/buffers.hpp"
#include "tpp/link/cpp/closure.hpp"
#include "tpp/link/cpp/parked.hpp"
#include "tpp/link/cpp/status.hpp"
#include "tpp/link/cpp/stream_table.hpp"
#include "tpp/link/cpp/types.hpp"

namespace tpp::link {

/** The state of a link without its storage, and its accessors: the private base of LinkBase, which alone makes one. */
class LinkState {
 public:
  /** Ok when the link was initialised, else why not; every other call then returns InvalidArgument. @return Status::Ok, or the error as above */
  Status status() const {
    return init_;
  }
  /// True when the link was initialised. @return true when the link was initialised
  bool ok() const {
    return init_.ok();
  }
  /** The C handle, for the functions of tpp/link.h that this class does not wrap. @return the C handle, for the functions of tpp/link.h that this class does not wrap */
  tpp_link* handle() const {
    return c_;
  }
  /// The count of the name table of the Config the link was made with (a service checks it against its table). @return the count of the name table of the Config the link was made with (a service checks it against its table)
  std::uint32_t names_count() const {
    return names_count_;
  }
  /// The digest of that name table. @return the digest of that name table
  std::uint32_t names_digest() const {
    return names_digest_;
  }
  /// The schema digest of that Config. @return the schema digest of that Config
  std::uint32_t schema_digest() const {
    return schema_digest_;
  }
  /** How many replies the link keeps for the core now (Limits::parked): taken from a handler with Ok and not yet accepted by the core. @return how many replies the link keeps for the core now (Limits::parked) */
  std::uint32_t parked_replies() const {
    return parked_.count();
  }
  /// Why pump did not start its latest handshake: InvalidArgument (no Config::nonce), Io (it gave 0), else Ok. @return Status::Ok, or the error as above
  Status nonce_status() const {
    return nonce_refused_;
  }
  /** Why the latest unit size was refused (mtu_changed, so an UP or UNIT event of the driver): InvalidArgument for 0 or above Limits::mtu, else Ok. Connection::status() says it. @return Status::Ok, or the error as above */
  Status unit_status() const {
    return unit_refused_;
  }
  /** The session state. @return the session state */
  State state() const {
    return static_cast<State>(tpp_link_get_state(c_));
  }
  /** When tick must run next, in the caller's milliseconds; UINT64_MAX when no timer runs. @return when tick must run next, in the caller's milliseconds */
  std::uint64_t next_deadline() const {
    return tpp_link_next_deadline(c_);
  }

 protected:
  LinkState() = default;                     ///< Made by LinkBase only.
  tpp_link* c_ = nullptr;                    /**< The C link, null until a successful start. */
  Status init_{Status::InvalidArgument};     ///< The result of start.
  bool connected_ = false;                   ///< What pump last saw of Transport::connected().
  Status nonce_refused_{};                   /**< Why pump did not start its latest handshake: InvalidArgument (no Config::nonce), Io (it gave 0), else Ok. */
  Status unit_refused_{};                    ///< Why the latest unit size was refused.
  std::uint32_t held_ = 0;                   /**< Bytes of the unit in tx_ that the transport refused. */
  std::uint32_t max_mtu_ = 0;                ///< Limits::mtu.
  std::uint32_t names_count_ = 0;            /**< Config::names_count. */
  std::uint32_t names_digest_ = 0;           /**< Config::names_digest. */
  std::uint32_t schema_digest_ = 0;          ///< Config::schema_digest.
  std::uint64_t now_ = 0;                    ///< The time of the latest entry point.
  LinkBuffers b_{};                          /**< The storage. */
  std::uint32_t (*nonce_)() = nullptr;       ///< Config::nonce.
  EventFn ev_fn_ = nullptr;                  /**< The event thunk. */
  Closure ev_data_{};                        ///< The event handler.
  Pending ping_{};                           /**< The PING in flight. */
  [[no_unique_address]] TraceHook trace_{};  ///< The trace hook (empty without TPP_LINK_TRACE).
  StreamTable streams_{};                    /**< The open streaming calls. */
  ParkTable parked_{};                       ///< The replies that the core refused with WouldBlock and the link keeps (parked.hpp).
};

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_STATE_HPP_
