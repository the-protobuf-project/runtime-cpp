// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/benches/peer.h One end of the benchmark: a link, its pump and buffers, and
 * the wall clock they run on. @ingroup link_benches */
#ifndef TPP_HOST_BENCH_PEER_H_
#define TPP_HOST_BENCH_PEER_H_

#include <chrono>
#include <cstdint>
#include <vector>

#include "link/drivers/shared/pump.h"
#include "tpp/link.h"

namespace tpp_bench {
/// Largest message of the table.
constexpr std::uint32_t kMaxMessage = 1024;

/// Nanoseconds on the wall clock. @return the time, in ns
inline std::uint64_t NowNs() {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

/// One end: a link, its pump and buffers.
struct Peer {
  /// Builds the link over the transport ops; check ok. @param ops the transport
  /// @param user the user of the link's callbacks @param on_message the message callback
  void Init(const tpp_link_transport_ops& ops, void* user,
            std::int32_t (*on_message)(void*, const tpp_link_message*)) {
    codec = TPP_LINK_CODEC_RAW;
    cfg.struct_size = sizeof(cfg);
    cfg.abi_version = TPP_LINK_ABI_VERSION;
    cfg.codecs = &codec;
    cfg.codecs_len = 1;
    cfg.transport_flags = ops.flags;
    cfg.mtu = ops.mtu;
    cfg.max_packet = ops.mtu;
    cfg.channels = 4;
    cfg.max_message = kMaxMessage;
    cfg.rx_slots = 4;
    cfg.tx_slots = 4;
    cfg.names_count = 1;
    cfg.names_digest = 0xB0A4C011U;
    cfg.schema_digest = 1;
    cfg.user = user;
    cfg.on_message = on_message;
    const std::uint32_t size = tpp_link_state_size(&cfg);
    mem.assign(size / 8U + 2U, 0U);
    tx.assign(tpp_link_wire_unit_size(&cfg) + 8U, 0U);
    rx.assign(ops.mtu + 8U, 0U);
    tpp_host_pump_config pc = {};
    ok = size != 0U && tpp_link_init(mem.data(), size, &cfg, &link) == TPP_LINK_OK;
    pc.link = link;
    ops_copy = ops;
    pc.ops = &ops_copy;
    pc.tx_buf = tx.data();
    pc.tx_cap = static_cast<std::uint32_t>(tx.size());
    pc.rx_buf = rx.data();
    pc.rx_cap = static_cast<std::uint32_t>(rx.size());
    ok = ok && tpp_host_pump_init(&pump, &pc) == TPP_LINK_OK;
  }
  /// One pump step at the wall clock. @param t0_ns the start of the run on the wall
  /// clock, in ns: the link's time is 1000 ms plus the time since
  void Step(std::uint64_t t0_ns) {
    (void)tpp_host_pump_step(&pump, 1000U + (NowNs() - t0_ns) / 1000000U);
  }
  /// The link.
  tpp_link* link = nullptr;
  /// The configuration and the codec it points to.
  tpp_link_config cfg = {};
  /// Codec id.
  std::uint8_t codec = 0;
  /// The ops the pump copied from.
  tpp_link_transport_ops ops_copy = {};
  /// The pump.
  tpp_host_pump pump = {};
  /// Link memory and buffers.
  std::vector<std::uint64_t> mem;
  /// Transmit buffer.
  std::vector<std::uint8_t> tx;
  /// Receive buffer.
  std::vector<std::uint8_t> rx;
  /// True when initialised.
  bool ok = false;
};
}  // namespace tpp_bench

#endif  // TPP_HOST_BENCH_PEER_H_
