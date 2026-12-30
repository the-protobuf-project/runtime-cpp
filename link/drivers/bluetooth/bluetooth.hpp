// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/bluetooth.hpp
 * The Bluetooth driver for the C++ layer, peripheral role (api.md sections 1.4 and 7.1):
 * bluetooth::Connect starts the stack, advertises and owns the stack, bluetooth::Use
 * borrows one that the application registered (bluetooth::Register) before it started it
 * and never stops it; both fill a Storage<L> and return the Connection, the same type for
 * every transport. The binding's own bytes (state, queue) are a bluetooth::Memory, which
 * may be a constinit static. A failure comes back as a Status and leaves the storage
 * empty and reusable. The facts stated are BOUNDARIES, INTEGRITY, ORDERED and RELIABLE;
 * see connect.h for the unit size, for what a full queue does (Connect disconnects, Use
 * reports DOWN and UP again) and for the nonce source (Config::nonce, else the board's).
 * Without a stack (the stub port) both factories return Unsupported.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_DRIVERS_BLUETOOTH_BLUETOOTH_HPP_
#define TPP_LINK_DRIVERS_BLUETOOTH_BLUETOOTH_HPP_

#include <cstdint>

#include "link/drivers/bluetooth/connect.h"
#include "link/drivers/conn/make.hpp"
#include "link/drivers/shared/board_nonce.hpp"

namespace tpp::link::bluetooth {

/** What the application chooses for Bluetooth; the largest unit and the queue come with
 * the Memory. */
struct Options {
  /// An encrypted link is required (Register and Connect; Use ignores it).
  bool encrypted = false;
  /// Null, or receives the stack's own code when the status is Io.
  int* os_error = nullptr;
};

/**
 * The binding's bytes beyond the Storage: its state, the record being read and the queue
 * of MaxUnit (20..514) and Slots (a power of two, 2..64) records. Give it to Connect or
 * Use; it belongs to the Connection until that is closed, so declare it before the
 * Storage (it ends after it). Constant-initialised.
 */
template <std::uint32_t MaxUnit = 244, std::uint32_t Slots = 8> class Memory {
  static_assert(MaxUnit >= 20 && MaxUnit <= TPP_LINK_BLUETOOTH_MAX_UNIT,
                "the largest unit is 20..514");
  static_assert(Slots >= 2 && Slots <= 64 && (Slots & (Slots - 1)) == 0,
                "the queue has a power of two of slots, 2..64");

 public:
  static constexpr std::uint32_t kMaxUnit = MaxUnit;  ///< The largest unit.
  static constexpr std::uint32_t kSlots = Slots;      ///< The queue's slots.
  /** Empty. */
  constexpr Memory() = default;
  /** The bytes, aligned to 8. @return the bytes, aligned to 8 */
  void* data() {
    return bytes_;
  }
  /** Their count. @return the number of bytes */
  static constexpr std::uint32_t size() {
    return kBytes;
  }

 private:
  /// A record of the queue, rounded to 8.
  static constexpr std::uint32_t kRecord = (8U + MaxUnit + 7U) & ~7U;
  /// The most the binding needs.
  static constexpr std::uint32_t kBytes =
      TPP_LINK_BLUETOOTH_STATE_BYTES + kRecord + Slots * (16U + kRecord);
  /// The state, the record and the queue.
  alignas(8) std::uint8_t bytes_[kBytes] = {};
};

/** The options as the C driver takes them, for the Memory type M. @param o the options
 * @return the options as the C driver takes them, for the Memory type M */
template <class M> tpp_link_bluetooth_options ToC(const Options& o) {
  return {.struct_size = sizeof(tpp_link_bluetooth_options),
          .abi_version = TPP_LINK_ABI_VERSION,
          .max_unit = M::kMaxUnit,
          .queue_slots = M::kSlots,
          .encrypted = o.encrypted ? 1U : 0U,
          .os_error = o.os_error};
}

/**
 * Adds Link's service to the stack's table, before the stack runs; for Use (Connect does
 it itself). Io (the stack refused: options.os_error gets its code),
 * BadState (registered before with another encrypted), Unsupported (no stack).
 @param stack the port of the stack @param options the options @return Status::Ok, or the
 error as above */
inline Status Register(tpp_bt_port& stack, const Options& options = {}) {
  const tpp_link_bluetooth_options c = ToC<Memory<>>(options);
  return Status::from_c(tpp_link_bluetooth_register(&stack, &c));
}

/**
 * Registers the service, starts the stack, advertises under name (1..29 bytes) and builds
 the link in storage. The storage owns the stack: releasing it, closing
 * the Connection or ending the storage offers the CLOSE once and stops the stack.
 InvalidArgument (name, config, a memory that is too small), Unsupported (a
 * config.mtu above the largest unit, no stack), Io (options.os_error gets the stack's
 code) or BadState (the storage is in use).
 @param storage the caller memory the object is built in @param memory the memory of the
 binding @param name the name to advertise, 1 to 29 bytes @param config the configuration
 @param options the options @return the connection, or the error as above */
template <Limits L, class M>
Result<Connection> Connect(Storage<L>& storage, M& memory, const char* name,
                           const Config& config, const Options& options = {}) {
  const tpp_link_bluetooth_options c = ToC<M>(options);
  return detail::Make(
      storage, config, detail::BoardNonce, 0, nullptr, [&](tpp_link_conn& conn) {
        return name == nullptr ? TPP_LINK_E_INVALID_ARGUMENT
                               : tpp_link_bluetooth_attach(&conn, nullptr, name, &c,
                                                           memory.data(), memory.size());
      });
}

/**
 * Builds the link over a stack that the application registered the service in and
 started: the storage binds to it and never stops it, its advertising or its
 * connection; releasing it offers the CLOSE once and unbinds. As Connect, and BadState
 for a stack that was not registered or is bound to another conn.
 @param storage the caller memory the object is built in @param memory the memory of the
 binding @param stack the port of a stack the application started @param config the
 configuration @param options the options @return the connection, or the error as above */
template <Limits L, class M>
Result<Connection> Use(Storage<L>& storage, M& memory, tpp_bt_port& stack,
                       const Config& config, const Options& options = {}) {
  const tpp_link_bluetooth_options c = ToC<M>(options);
  return detail::Make(storage, config, detail::BoardNonce, 0, nullptr,
                      [&](tpp_link_conn& conn) {
                        return tpp_link_bluetooth_attach(&conn, &stack, nullptr, &c,
                                                         memory.data(), memory.size());
                      });
}

}  // namespace tpp::link::bluetooth

#endif  // TPP_LINK_DRIVERS_BLUETOOTH_BLUETOOTH_HPP_
