// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/ops_transport.hpp OpsTransport: a transport over the
 * operations of a conn, as LinkBase::pump takes it (conn.hpp includes it).
 * @ingroup link_conn */
#ifndef TPP_LINK_DRIVERS_CONN_OPS_TRANSPORT_HPP_
#define TPP_LINK_DRIVERS_CONN_OPS_TRANSPORT_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "link/drivers/conn/conn.h"
#include "tpp/link.hpp"

namespace tpp::link {

/** What a transport offers to LinkBase::pump: the operations of a conn. Always connected:
 * the first pump starts the handshake (not with an events hook: events.hpp). */
class OpsTransport {
 public:
  /** Over the operations of a conn, which must outlive it. @param ops the operations of
   * the conn */
  explicit OpsTransport(const tpp_link_transport_ops& ops) : ops_(ops) {}
  /** What the transport promises. @return what the transport promises */
  Facts facts() const {
    return {.mtu = ops_.mtu,
            .boundaries = (ops_.flags & TPP_LINK_T_BOUNDARIES) != 0,
            .integrity = (ops_.flags & TPP_LINK_T_INTEGRITY) != 0,
            .ordered = (ops_.flags & TPP_LINK_T_ORDERED) != 0,
            .reliable = (ops_.flags & TPP_LINK_T_RELIABLE) != 0};
  }
  /** Sends one unit: Ok or WouldBlock. @param unit the payload bytes @return Status::Ok,
   * or the error as above */
  Status send(std::span<const std::byte> unit) {
    return Status::from_c(ops_.send(ops_.user,
                                    reinterpret_cast<const std::uint8_t*>(unit.data()),
                                    static_cast<std::uint32_t>(unit.size())));
  }
  /** Receives one unit or chunk; 0 bytes when none waits. @param buf the buffer @return
   * the bytes received, 0 when none waits, or the error */
  Result<std::size_t> receive(std::span<std::byte> buf) {
    std::uint32_t n = 0;
    const std::int32_t rc =
        ops_.receive(ops_.user, reinterpret_cast<std::uint8_t*>(buf.data()),
                     static_cast<std::uint32_t>(buf.size()), &n);
    if (rc != TPP_LINK_OK) {
      return Status::from_c(rc);
    }
    return std::size_t{n};
  }
  /** Always true while the conn exists. @return true */
  bool connected() const {
    return true;
  }

 private:
  const tpp_link_transport_ops& ops_;  ///< The operations.
};

}  // namespace tpp::link

#endif  // TPP_LINK_DRIVERS_CONN_OPS_TRANSPORT_HPP_
