// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/memory.hpp
 * The memory driver for the C++ layer (api.md section 1.4): the transport is one end of a
 * wire of two ends that the application holds. memory::Connect takes the end over, so
 * closing the Connection closes the end; memory::Use borrows it and leaves it as it was.
 * Both fill a Storage<L> and return the Connection, the same type for every transport.
 * Wire holds the two queues of a wire. The nonce source is Config::nonce, or the
 * operating system's generator when the Config gives none.
 * @ingroup link_memory */
#ifndef TPP_LINK_DRIVERS_MEMORY_MEMORY_HPP_
#define TPP_LINK_DRIVERS_MEMORY_MEMORY_HPP_

#include <cstdint>

#include "link/drivers/conn/make.hpp"
#include "link/drivers/shared/board_nonce.hpp"
#include "link/drivers/memory/connect.h"

namespace tpp::link::memory {

/** One end of a wire: the wire and which end (0 or 1). */
struct End {
  tpp_host_pair* pair = nullptr;  ///< The wire, which must outlive every link over it.
  std::uint32_t index = 0;        ///< 0 or 1.
};

/** What the application chooses for the memory driver. */
struct Options {
  /// TPP_LINK_T_* bits the link needs of the transport; those the wire does not state are
  /// Unsupported.
  std::uint32_t require = 0;
  /// Null, or receives the bits that were required and are missing (0 otherwise).
  std::uint32_t* missing = nullptr;
  /// Null, or the application's initialised signal (in the task that runs the loop): the
  /// Connection then has a wait that sleeps on it and a wake that wakes it; null: both
  /// are Unsupported.
  tpp_os_signal* wake_signal = nullptr;
};

/** A wire with two ends and room for Slots units of Mtu bytes in each direction; it
 * states the facts it is given (BOUNDARIES by default) and loses nothing. */
template <std::uint32_t Mtu, std::uint32_t Slots = 8> class Wire {
 public:
  /** Sets up both queues; check status(). @param flags the TPP_LINK_T_* facts of both
   * ends */
  explicit Wire(std::uint32_t flags = TPP_LINK_T_BOUNDARIES) {
    tpp_host_pair_config c = {};
    c.mtu = Mtu;
    c.flags = flags;
    c.mem_ab = ab_;
    c.mem_ab_len = sizeof ab_;
    c.mem_ba = ba_;
    c.mem_ba_len = sizeof ba_;
    init_ = Status::from_c(tpp_host_pair_init(&pair_, &c));
  }
  /** Not copyable: the ends point into it. */
  Wire(const Wire&) = delete;
  /** Not assignable. */
  Wire& operator=(const Wire&) = delete;
  /** Ok when the wire was set up. @return Status::Ok, or the error as above */
  Status status() const {
    return init_;
  }
  /** End 0. @return end 0 */
  End a() {
    return {&pair_, 0};
  }
  /** End 1. @return end 1 */
  End b() {
    return {&pair_, 1};
  }

 private:
  /// The result of tpp_host_pair_init.
  Status init_{Status::InvalidArgument};
  tpp_host_pair pair_{};                               ///< The wire.
  std::uint8_t ab_[TPP_HOST_QUEUE_MEM(Slots, Mtu)]{};  ///< The queue from end 0 to end 1.
  std::uint8_t ba_[TPP_HOST_QUEUE_MEM(Slots, Mtu)]{};  ///< The queue from end 1 to end 0.
};

/** Takes end over and builds the link in storage; closing the Connection closes the end.
 * InvalidArgument, Unsupported, BadState (the end is closed or the storage in use).
 * @param storage the caller memory the object is built in @param end the end to take over
 * @param config the configuration @param options the options @return the connection, or
 * the error as above */
template <Limits L>
Result<Connection> Connect(Storage<L>& storage, End end, const Config& config,
                           const Options& options = {}) {
  return detail::Make(storage, config, detail::BoardNonce, options.require,
                      options.missing, [&](tpp_link_conn& conn) {
                        return tpp_link_memory_attach_signal(&conn, end.pair, end.index,
                                                             1, options.wake_signal);
                      });
}

/** Builds the link over end, which the storage only borrows: closing the Connection
 * leaves the end open and usable. @param storage the caller memory the object is built in
 * @param end the end to borrow @param config the configuration @param options the options
 * @return the connection, or the error as above */
template <Limits L>
Result<Connection> Use(Storage<L>& storage, End end, const Config& config,
                       const Options& options = {}) {
  return detail::Make(storage, config, detail::BoardNonce, options.require,
                      options.missing, [&](tpp_link_conn& conn) {
                        return tpp_link_memory_attach_signal(&conn, end.pair, end.index,
                                                             0, options.wake_signal);
                      });
}

}  // namespace tpp::link::memory

#endif  // TPP_LINK_DRIVERS_MEMORY_MEMORY_HPP_
