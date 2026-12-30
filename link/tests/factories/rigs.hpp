// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/factories/rigs.hpp
 * The three transports of the factory tests, each as a rig: two storages are filled by
 * the factory of its driver (MakeA and MakeB are the only lines that name a transport)
 * and a test body that takes a rig works for all of them.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_FACTORIES_RIGS_HPP_
#define TPP_LINK_TESTS_FACTORIES_RIGS_HPP_

#include <cstdint>
#include <cstdio>

#include "link/drivers/memory/memory.hpp"
#include "link/drivers/serial/serial.hpp"
#include "link/drivers/udp/udp.hpp"

namespace factories {

using namespace tpp::link;  // NOLINT: a test header

/** Both ends use these limits: stream = true so that the one body also runs over a byte
 * stream. */
inline constexpr Limits kLimits{
    .max_packet = 244, .mtu = 244, .max_message = 64, .stream = true};
/** What a factory fills. */
using Store = Storage<kLimits>;

/** Two UDP sockets on 127.0.0.1 that name each other: both are made by Connect and owned
 * by their storage. */
class UdpRig {
 public:
  /** Learns two free ports. */
  UdpRig() {
    tpp_host_udp a, b;  // learn two free ports, then let them go
    ok_ = tpp_host_udp_open(&a, nullptr, 0, 0) == TPP_LINK_OK &&
          tpp_host_udp_open(&b, nullptr, 0, 0) == TPP_LINK_OK;
    port_a_ = tpp_host_udp_port(&a);
    port_b_ = tpp_host_udp_port(&b);
    tpp_host_udp_close(&a);
    tpp_host_udp_close(&b);
    std::snprintf(to_a_, sizeof to_a_, "127.0.0.1:%u", static_cast<unsigned>(port_a_));
    std::snprintf(to_b_, sizeof to_b_, "127.0.0.1:%u", static_cast<unsigned>(port_b_));
  }
  /** True when two ports were found. */
  bool ok() const {
    return ok_;
  }
  /** The factory line of end A. */
  Result<Connection> MakeA(Store& s, const Config& c) {
    return udp::Connect(s, to_b_, c, udp::Options{.bind_port = port_a_});
  }
  /** The factory line of end B. */
  Result<Connection> MakeB(Store& s, const Config& c) {
    return udp::Connect(s, to_a_, c, udp::Options{.bind_port = port_b_});
  }

 private:
  bool ok_ = false;                        ///< Both ports were found.
  std::uint16_t port_a_ = 0, port_b_ = 0;  ///< The local ports of A and B.
  char to_a_[32] = {}, to_b_[32] = {};     ///< The addresses that reach A and B.
};

/** A pty: end A borrows the master side the rig holds (Use), end B opens the device by
 * its path (Connect). */
class SerialRig {
 public:
  /** Opens the master side. */
  SerialRig() {
    const tpp_host_pty_config c = {0, tx_, sizeof tx_};
    ok_ = tpp_host_pty_open_master(&master_, &c, path_, sizeof path_) == TPP_LINK_OK;
  }
  /** Closes the master side. */
  ~SerialRig() {
    tpp_host_pty_close(&master_);
  }
  /** Not copyable. */
  SerialRig(const SerialRig&) = delete;
  /** Not assignable. */
  SerialRig& operator=(const SerialRig&) = delete;
  /** True when the pty was opened. */
  bool ok() const {
    return ok_;
  }
  /** The factory line of end A. */
  Result<Connection> MakeA(Store& s, const Config& c) {
    return serial::Use(s, master_.fd, c);
  }
  /** The factory line of end B. */
  Result<Connection> MakeB(Store& s, const Config& c) {
    return serial::Connect(s, path_, c);
  }
  /** The path of the slave device. */
  const char* path() const {
    return path_;
  }
  /** The master descriptor, which the rig owns. */
  int master_fd() const {
    return master_.fd;
  }

 private:
  bool ok_ = false;            ///< The pty was opened.
  tpp_host_pty master_ = {};   ///< The master side.
  std::uint8_t tx_[512] = {};  ///< Its buffer for bytes accepted and not yet written.
  char path_[128] = {};        ///< The slave device.
};

/** A wire of two ends: end A is taken over (Connect), end B is borrowed (Use). */
class MemoryRig {
 public:
  /** True when the wire was set up. */
  bool ok() const {
    return wire_.status().ok();
  }
  /** The factory line of end A. */
  Result<Connection> MakeA(Store& s, const Config& c) {
    return memory::Connect(s, wire_.a(), c);
  }
  /** The factory line of end B. */
  Result<Connection> MakeB(Store& s, const Config& c) {
    return memory::Use(s, wire_.b(), c);
  }
  /** The wire. */
  memory::Wire<244>& wire() {
    return wire_;
  }

 private:
  memory::Wire<244> wire_;  ///< The wire.
};

}  // namespace factories

#endif  // TPP_LINK_TESTS_FACTORIES_RIGS_HPP_
