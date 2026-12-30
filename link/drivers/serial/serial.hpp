// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/serial.hpp
 * The serial driver for the C++ layer (api.md section 1.4): serial::Connect opens a tty
 * device by its path and owns it, serial::Use borrows an open descriptor and never closes
 * it; both fill a Storage<L> and return the Connection, the same type for every
 * transport. The facts stated are ORDERED only: Link frames the byte stream, so the
 * Limits need stream = true (else Unsupported, naming BOUNDARIES). The nonce source is
 * Config::nonce, or the operating system's generator when the Config gives none.
 * @ingroup link_serial */
#ifndef TPP_LINK_DRIVERS_SERIAL_SERIAL_HPP_
#define TPP_LINK_DRIVERS_SERIAL_SERIAL_HPP_

#include <cstdint>

#include "link/drivers/conn/make.hpp"
#include "link/drivers/shared/board_nonce.hpp"
#include "link/drivers/serial/connect.h"

namespace tpp::link::serial {

/** What the application chooses for a serial line. */
struct Options {
  /// The unit size stated, 20..65535; 0 is TPP_HOST_PTY_DEFAULT_MTU. Out of range is
  /// Unsupported.
  std::uint32_t mtu = 0;
  /// TPP_LINK_T_* bits the link needs of the transport: a line is ORDERED and nothing
  /// more, so RELIABLE is Unsupported.
  std::uint32_t require = 0;
  /// Null, or receives the bits that were required and are missing (0 otherwise).
  std::uint32_t* missing = nullptr;
  int* os_error = nullptr;  ///< Null, or receives errno when the status is Io.
  /// Null, or the application's initialised signal (in the task that runs the loop) that
  /// Connection::wake wakes and wait sleeps on, for a UART port with none of its own;
  /// null there: wake is Unsupported.
  tpp_os_signal* wake_signal = nullptr;
};

/** The options as the C driver takes them. @param o the options @return the options as
 * the C driver takes them */
inline tpp_link_serial_options ToC(const Options& o) {
  return {.struct_size = sizeof(tpp_link_serial_options),
          .abi_version = TPP_LINK_ABI_VERSION,
          .mtu = o.mtu,
          .reserved = 0,
          .missing = nullptr,
          .os_error = o.os_error,
          .wake_signal = o.wake_signal};
}

/**
 * Opens the tty device at path, raw and non-blocking, and builds the link in storage. The
 storage owns the descriptor. InvalidArgument, Unsupported, Io (the
 * device cannot be opened or set up: options.os_error gets errno) or BadState (the
 storage is in use).
 @param storage the caller memory the object is built in @param path the path of the tty
 device @param config the configuration @param options the options @return the connection,
 or the error as above */
template <Limits L>
Result<Connection> Connect(Storage<L>& storage, const char* path, const Config& config,
                           const Options& options = {}) {
  const tpp_link_serial_options c = ToC(options);
  return detail::Make(storage, config, detail::BoardNonce, options.require,
                      options.missing, [&](tpp_link_conn& conn) {
                        return path == nullptr
                                   ? TPP_LINK_E_INVALID_ARGUMENT
                                   : tpp_link_serial_attach(&conn, path, -1, &c);
                      });
}

/** Builds the link over an open non-blocking tty descriptor of the caller's (else
 * InvalidArgument). The storage never closes it or changes its modes. @param storage the
 * caller memory the object is built in @param fd an open non-blocking tty descriptor
 * @param config the configuration @param options the options @return the connection, or
 * the error as above */
template <Limits L>
Result<Connection> Use(Storage<L>& storage, int fd, const Config& config,
                       const Options& options = {}) {
  const tpp_link_serial_options c = ToC(options);
  return detail::Make(storage, config, detail::BoardNonce, options.require,
                      options.missing, [&](tpp_link_conn& conn) {
                        return tpp_link_serial_attach(&conn, nullptr, fd, &c);
                      });
}

}  // namespace tpp::link::serial

#endif  // TPP_LINK_DRIVERS_SERIAL_SERIAL_HPP_
