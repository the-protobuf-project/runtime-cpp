/**
 * @file udp.hpp
 * The UDP driver (link/drivers/udp, C) as a Transport of the C++ layer: facts, send, receive and connected.
 */
#ifndef TPP_LINK_EXAMPLES_UDP_HPP_
#define TPP_LINK_EXAMPLES_UDP_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include "link/drivers/udp/udp.h"
#include "tpp/link.hpp"

/** One UDP endpoint on 127.0.0.1. Give it to Link::pump. */
class Udp {
 public:
  /** Opens a socket on a free port. */
  Udp() { (void)tpp_host_udp_open(&u_, "127.0.0.1", 0, 0); }
  /** Closes the socket. */
  ~Udp() { tpp_host_udp_close(&u_); }
  /** Not copyable: it owns a socket. */
  Udp(const Udp&) = delete;
  /** Not assignable. */
  Udp& operator=(const Udp&) = delete;
  /** Sets the peer; true when the socket is ready to use. */
  bool connect(const Udp& peer) {
    return tpp_host_udp_connect(&u_, "127.0.0.1", tpp_host_udp_port(&peer.u_)) == TPP_LINK_OK &&
           tpp_host_udp_ops(&u_, &ops_) == TPP_LINK_OK;
  }
  /** What UDP promises: whole datagrams, and nothing else. Link adds the checksum, the order and the retries. */
  static constexpr tpp::link::Facts facts() { return {.mtu = TPP_HOST_UDP_MTU, .boundaries = true}; }
  /** Sends one unit. */
  tpp::link::Status send(std::span<const std::byte> unit) {
    return tpp::link::Status::from_c(
        ops_.send(ops_.user, reinterpret_cast<const std::uint8_t*>(unit.data()), static_cast<std::uint32_t>(unit.size())));
  }
  /** Receives one unit; 0 bytes when none waits. */
  tpp::link::Result<std::size_t> receive(std::span<std::byte> buf) {
    std::uint32_t n = 0;
    const std::int32_t rc =
        ops_.receive(ops_.user, reinterpret_cast<std::uint8_t*>(buf.data()), static_cast<std::uint32_t>(buf.size()), &n);
    if (rc != TPP_LINK_OK) return tpp::link::Status::from_c(rc);
    return std::size_t{n};
  }
  /** True once connect succeeded. */
  bool connected() const { return ops_.send != nullptr; }

 private:
  tpp_host_udp u_{};              ///< The socket.
  tpp_link_transport_ops ops_{};  ///< Its operations, filled by connect.
};

#endif  // TPP_LINK_EXAMPLES_UDP_HPP_
