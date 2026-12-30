// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/rt/rt_can.cc The CAN mode of the real-time peer: the
 * link is made by the CAN driver's factory over the test-only UDP frame port (one CAN
 * frame in each datagram); see rt_peer.h. @ingroup link_tests */
#include <cstdio>

#include "link/tests/interop/peer/rt/rt_peer.h"

namespace tpp_interop {
namespace {
/// The identifiers of the two roles: A sends on 0x100 and receives on 0x101, B the other
/// way round (11 bits).
constexpr std::uint32_t kIdA = 0x100, kIdB = 0x101;
/// The most steps of the conn in one round: a frame goes out in each, and the round ends
/// when a step sent none.
constexpr int kMaxSteps = 256;
}  // namespace

/// Sets the link up over CAN frames, made by the CAN driver's factory on the UDP frame
/// port. @return false, with an err line, when the flags are not 5 or the link refuses
/// the setup
bool RtPeer::InitCan(const LinkSetup& s) {
  if (s.flags !=
      (TPP_LINK_T_BOUNDARIES |
       TPP_LINK_T_ORDERED)) {  // spec.md 4.8: boundaries and order, and nothing else
    Print("err init failed: FLAGS must be 5 over CAN frames");
    return false;
  }
  const std::string name =
      "127.0.0.1:" + std::to_string(a_.local) + ",127.0.0.1:" + std::to_string(a_.peer);
  PeerLink::Factory f;
  f.make = [this, s, name](const tpp_link_config& cfg, tpp_link** out) {
    tpp_link_can_options o = {};
    o.struct_size = sizeof(o);
    o.abi_version = TPP_LINK_ABI_VERSION;
    o.port = &port_;
    o.state = &can_;
    can_buf_.assign(TPP_LINK_CAN_BUFFER(s.unit), 0U);
    o.buffer = can_buf_.data();
    o.buffer_len = static_cast<std::uint32_t>(can_buf_.size());
    o.tx_id = s.role == 0U ? kIdA : kIdB;
    o.rx_id = s.role == 0U ? kIdB : kIdA;
    o.flags = a_.fd ? TPP_CAN_F_FD | TPP_CAN_F_BRS : 0U;
    o.txdl = a_.fd ? 64U : 8U;
    o.unit = s.unit;  // BS 0 and STmin 0: what this node asks of the peer's sender
    conn_mem_.assign(tpp_link_conn_memory_size(&cfg) / 8U + 2U, 0U);
    const std::int32_t rc =
        tpp_link_can_connect(&conn_, name.c_str(), &o, &cfg, conn_mem_.data(),
                             static_cast<std::uint32_t>(conn_mem_.size() * 8U));
    if (rc == TPP_LINK_OK) {
      *out = tpp_link_conn_link(&conn_);
    }
    return rc;
  };
  f.release = [this]() { tpp_link_conn_close(&conn_); };
  link_.SetFactory(std::move(f));
  const std::int32_t rc = link_.Init(s);
  if (rc != TPP_LINK_OK) {
    Print("err init refused with " + std::to_string(rc));
    return false;
  }
  ready_ = true;  // no Up: the driver's UP event starts the handshake in the first step
  return true;
}

/// Steps the CAN conn until a step sends no frame, at most kMaxSteps times. @return true
/// when it stopped at kMaxSteps, so more frames may be waiting
bool RtPeer::StepCan() {
  for (int i = 0; i < kMaxSteps; ++i) {
    std::uint64_t next = 0;
    (void)tpp_link_conn_step(&conn_, now_, &next);
    if (tpp_can_udp_pending(&port_) == 0U) {
      return false;  // no frame went out in that step: nothing more to do now
    }
  }
  return true;
}

/// The descriptor to wait on: the CAN frame port or the UDP socket, -1 before init.
int RtPeer::Fd() const {
  return !ready_ ? -1 : (a_.can ? tpp_can_udp_fd(&port_) : udp_.fd);
}

/// Writes the ISO-TP counters of the CAN conn to stderr, when it has them.
void RtPeer::PrintCanCounters() const {
  const tpp_isotp_counters* c = tpp_link_can_counters(&conn_);
  if (c == nullptr) {
    return;
  }
  std::fprintf(stderr,
               "can-counters bad_frame %u unexpected %u seq %u rx_full %u n_as %u n_ar "
               "%u n_bs %u n_cr %u rx_overrun %u fc_abort %u\n",
               c->bad_frame, c->unexpected, c->seq, c->rx_full, c->n_as, c->n_ar, c->n_bs,
               c->n_cr, c->rx_overrun, c->fc_abort);
  std::fflush(stderr);
}

}  // namespace tpp_interop
