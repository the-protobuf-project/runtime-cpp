// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/rt/rt_setup.cc Setting up the real-time peer on its init
 * command: link, socket, bad link and pump; see rt_peer.h. @ingroup link_tests */
#include <cstdio>

#include "link/tests/interop/peer/rt/rt_peer.h"
#include "link/tests/soak/rng.h"

namespace tpp_interop {

/// Sets the link up from the init numbers n: over CAN, or over a UDP socket behind a bad
/// link and a pump. @return false, with an err line, when any step fails
bool RtPeer::Init(const std::vector<std::uint64_t>& n) {
  if (ready_) {
    Print("err already initialised");
    return false;
  }
  const LinkSetup s = SetupOf(n);
  if (a_.can) {
    return InitCan(s);
  }
  if (s.flags !=
      TPP_LINK_T_BOUNDARIES) {  // Q229: a UDP socket has boundaries and nothing else
    Print("err init failed: FLAGS must be 1 over UDP");
    return false;
  }
  const std::int32_t rc = link_.Init(s);
  if (rc != TPP_LINK_OK) {
    Print("err init refused with " + std::to_string(rc));
    return false;
  }
  if (tpp_host_udp_open(&udp_, "127.0.0.1", static_cast<std::uint16_t>(a_.local),
                        s.unit) != TPP_LINK_OK ||
      tpp_host_udp_connect(&udp_, "127.0.0.1", static_cast<std::uint16_t>(a_.peer)) !=
          TPP_LINK_OK ||
      tpp_host_udp_ops(&udp_, &inner_) != TPP_LINK_OK) {
    Print("err cannot open the UDP socket on port " + std::to_string(a_.local));
    return false;
  }
  slots_.assign(256, tpp_host_bad_slot{});
  data_.assign(std::size_t{256U} * s.unit, 0U);
  tpp_host_bad_config bc = {};
  bc.inner = inner_;
  bc.direction = TPP_HOST_BAD_SEND;
  bc.seed =
      tpp_soak::Mix(s.seed * 2U + s.role + 1U);  // the seeds of the soak's bad links
  if (a_.bad != nullptr) {  // no profile: a plain socket (all rates zero)
    bc.rates = a_.bad->rates;
    bc.delay_min_ms = a_.bad->delay_min_ms;
    bc.delay_max_ms = a_.bad->delay_max_ms;
    bc.reorder_hold_ms = a_.bad->hold_ms;
  }
  bc.slots = slots_.data();
  bc.slot_count = 256;
  bc.data = data_.data();
  bc.data_len = static_cast<std::uint32_t>(data_.size());
  bc.unit_max = s.unit;
  tx_.assign(2048, 0U);
  rx_.assign(
      s.unit,
      0U);  // Q227: a datagram longer than UNIT does not fit, so the socket drops it
  if (tpp_host_bad_init(&bad_, &bc) != TPP_LINK_OK ||
      tpp_host_bad_ops(&bad_, &ops_) != TPP_LINK_OK) {
    Print("err the bad link did not initialise");
    return false;
  }
  tpp_host_pump_config pc = {};
  pc.link = link_.link();
  pc.ops = &ops_;
  pc.tx_buf = tx_.data();
  pc.tx_cap = static_cast<std::uint32_t>(tx_.size());
  pc.rx_buf = rx_.data();
  pc.rx_cap = static_cast<std::uint32_t>(rx_.size());
  if (tpp_host_pump_init(&pump_, &pc) != TPP_LINK_OK) {
    Print("err the pump did not initialise");
    return false;
  }
  ready_ = true;
  (void)link_.Up(now_);  // the peer brings its transport up by itself
  return true;
}

}  // namespace tpp_interop
