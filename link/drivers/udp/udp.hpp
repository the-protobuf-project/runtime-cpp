// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/udp.hpp
 * The UDP driver for the C++ layer (api.md section 1.4): udp::Connect opens a socket and
 * owns it, udp::Use borrows one and never closes it; both fill a Storage<L> and return
 * the Connection, the same type for every transport. A failure comes back as a Status and
 * leaves the storage empty and reusable. The facts stated are BOUNDARIES only. Without a
 * Limits::stream the link has no frame buffer, which UDP does not need. The nonce source
 * is Config::nonce, or the operating system's generator when the Config gives none, so
 * the first handshake and every restart start from a random value.
 * @ingroup link_udp */
#ifndef TPP_LINK_DRIVERS_UDP_UDP_HPP_
#define TPP_LINK_DRIVERS_UDP_UDP_HPP_

#include <cstdint>

#include "link/drivers/conn/make.hpp"
#include "link/drivers/shared/board_nonce.hpp"
#include "link/drivers/udp/connect.h"

namespace tpp::link::udp {

/** What the application chooses for UDP; the defaults suit loopback and every network the
 * route to the peer reaches. */
struct Options {
  /// Connect: the local IPv4 address to bind; null is 0.0.0.0, so that the route to the
  /// peer picks it. Use ignores it.
  const char* bind_address = nullptr;
  /// Connect: the local port; 0 is any. Use ignores it.
  std::uint16_t bind_port = 0;
  /// The unit size stated, 24..TPP_HOST_UDP_MTU (1400); 0 is TPP_HOST_UDP_MTU. Out of
  /// range is Unsupported.
  std::uint32_t mtu = 0;
  /// TPP_LINK_T_* bits the link needs of the transport (ORDERED, RELIABLE): UDP has
  /// neither, so any is Unsupported.
  std::uint32_t require = 0;
  /// Null, or receives the bits that were required and are missing (0 otherwise).
  std::uint32_t* missing = nullptr;
  int* os_error = nullptr;  ///< Null, or receives errno when the status is Io.
  /// Null, or the application's initialised signal (in the task that runs the loop) that
  /// Connection::wake wakes and wait sleeps on; null: wake is Unsupported.
  tpp_os_signal* wake_signal = nullptr;
};

/** The options as the C driver takes them. @param o the options @return the options as
 * the C driver takes them */
inline tpp_link_udp_options ToC(const Options& o) {
  return {.struct_size = sizeof(tpp_link_udp_options),
          .abi_version = TPP_LINK_ABI_VERSION,
          .bind_ip = o.bind_address,
          .bind_port = o.bind_port,
          .mtu = o.mtu,
          .missing = nullptr,
          .os_error = o.os_error,
          .wake_signal = o.wake_signal};
}

/**
 * Opens a socket bound to options.bind_address (none: the wildcard address, and the
 kernel chooses the local address by the route to the peer) and
 * options.bind_port, sends to address (the peer, "a.b.c.d:port") and builds the link in
 storage. The storage owns the socket: releasing it, closing the Connection or ending the
 storage closes it. InvalidArgument (address, option, config), Unsupported,
 * Io (the operating system refused: options.os_error gets errno) or BadState (the storage
 is in use).
 @param storage the caller memory the object is built in @param address the peer,
 host:port @param config the configuration @param options the options @return the
 connection, or the error as above */
template <Limits L>
Result<Connection> Connect(Storage<L>& storage, const char* address, const Config& config,
                           const Options& options = {}) {
  const tpp_link_udp_options c = ToC(options);
  return detail::Make(storage, config, detail::BoardNonce, options.require,
                      options.missing, [&](tpp_link_conn& conn) {
                        return address == nullptr
                                   ? TPP_LINK_E_INVALID_ARGUMENT
                                   : tpp_link_udp_attach(&conn, address, -1, &c);
                      });
}

/**
 * Builds the link over a socket the caller made: a connected, non-blocking datagram
 socket (else InvalidArgument). The storage never closes it and
 * leaves its flags and address alone.
 @param storage the caller memory the object is built in @param socket a connected
 non-blocking datagram socket @param config the configuration @param options the options
 @return the connection, or the error as above */
template <Limits L>
Result<Connection> Use(Storage<L>& storage, int socket, const Config& config,
                       const Options& options = {}) {
  const tpp_link_udp_options c = ToC(options);
  return detail::Make(storage, config, detail::BoardNonce, options.require,
                      options.missing, [&](tpp_link_conn& conn) {
                        return tpp_link_udp_attach(&conn, nullptr, socket, &c);
                      });
}

}  // namespace tpp::link::udp

#endif  // TPP_LINK_DRIVERS_UDP_UDP_HPP_
