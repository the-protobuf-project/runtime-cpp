// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/benches/bench.cc The benchmark of one cell; see bench.h.
 * @ingroup link_benches */
#include "link/benches/bench.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "link/benches/peer.h"
#include "link/drivers/memory/pair.h"

namespace tpp_bench {
namespace {
/// The facts of the clean pair: a BLE-like binding, so Link adds nothing (no CRC trailer,
/// no progress ACKs).
constexpr std::uint32_t kFacts = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                                 TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
/// First id of the table.
constexpr std::uint32_t kId = 32;

/// The whole measurement: two peers, the stamps of the sends and the latencies of the
/// deliveries.
struct Run {
  /// B's delivery callback: the first 8 bytes of the payload are the message number.
  static std::int32_t OnMessage(void* u, const tpp_link_message* m) {
    Run* r = static_cast<Run*>(u);
    const std::uint64_t t = NowNs();
    std::uint64_t n = 0;
    if (m->payload_len >= 8U) {
      std::memcpy(&n, m->payload, 8);
    }
    if (m->payload_len != r->size || n >= r->stamp.size()) {
      r->bad = true;
    } else {
      if (r->recording) {
        r->lat.push_back(static_cast<double>(t - r->stamp[n]) / 1000.0);
      }
      ++r->delivered;
    }
    return TPP_LINK_OK;
  }
  /// The result of an acknowledged publish.
  static void OnResult(void* u, const tpp_link_result* r) {
    Run* run = static_cast<Run*>(u);
    if (r->status != 0U) {
      run->bad = true;
    }
    ++run->results;
  }
  /// Handshake: both up, step until both OPEN (the clock is the wall clock; nothing is
  /// lost, so this takes a few steps).
  bool Open() {
    t0 = NowNs();
    (void)tpp_link_transport_up(a.link, 0x1111U, 1000);
    (void)tpp_link_transport_up(b.link, 0x2222U, 1000);
    for (int i = 0; i < 1000 && !(tpp_link_get_state(a.link) == TPP_LINK_STATE_OPEN &&
                                  tpp_link_get_state(b.link) == TPP_LINK_STATE_OPEN);
         ++i) {
      a.Step(t0);
      b.Step(t0);
    }
    return tpp_link_get_state(a.link) == TPP_LINK_STATE_OPEN &&
           tpp_link_get_state(b.link) == TPP_LINK_STATE_OPEN;
  }
  /// Publishes and pumps until count more messages were delivered (and, acknowledged,
  /// answered); returns the wall time in seconds.
  double Phase(std::uint32_t count, bool ack) {
    stamp.assign(count, 0);
    delivered = results = 0;
    std::vector<std::uint8_t> payload(size, 0xA5);
    std::uint32_t sent = 0;
    std::uint64_t idle = 0;
    const std::uint64_t begin = NowNs();
    while ((delivered < count || (ack && results < count)) && !bad) {
      if (++idle > 100000000ULL) {
        bad = true;  // nothing can be this slow: the loop is stuck
      }
      while (sent < count) {
        const std::uint64_t t = NowNs();
        std::memcpy(payload.data(), &sent, 4);
        std::memset(payload.data() + 4, 0, 4);
        tpp_link_publish_args pa = {};
        pa.struct_size = sizeof(pa);
        pa.abi_version = TPP_LINK_ABI_VERSION;
        pa.payload = payload.data();
        pa.payload_len = size;
        pa.channel = 1;
        pa.id = kId;
        pa.flags = ack ? TPP_LINK_PUB_ACK : 0U;
        pa.user = this;
        pa.on_result = ack ? &Run::OnResult : nullptr;
        if (tpp_link_publish(a.link, &pa, 1000U + (t - t0) / 1000000U) != TPP_LINK_OK) {
          break;
        }
        stamp[sent++] = t;
        if (ack) {
          break;  // one acknowledged message in flight per channel
        }
      }
      a.Step(t0);
      b.Step(t0);
      if (ack) {
        a.Step(t0);
      }
    }
    return static_cast<double>(NowNs() - begin) / 1e9;
  }
  /// Peer A (publishes) and B (delivers).
  Peer a, b;
  /// The clock origin, the message size, and what the callbacks counted.
  std::uint64_t t0 = 0;
  /// Payload bytes.
  std::uint32_t size = 0;
  /// Deliveries and results seen in this phase.
  std::uint32_t delivered = 0, results = 0;
  /// A delivery or result was wrong.
  bool bad = false;
  /// Whether deliveries are timed.
  bool recording = false;
  /// Send time of each message of the phase, and the latencies measured.
  std::vector<std::uint64_t> stamp;
  /// Latencies in microseconds.
  std::vector<double> lat;
};
}  // namespace

CellResult RunCell(const Cell& c, std::uint32_t messages) {
  CellResult res;
  std::vector<std::uint8_t> ab(
      static_cast<std::size_t>(TPP_HOST_QUEUE_MEM(1024, c.packet))),
      ba(ab.size());
  tpp_host_pair pair = {};
  tpp_host_pair_config pc = {};
  pc.mtu = c.packet;
  pc.flags = kFacts;
  pc.mem_ab = ab.data();
  pc.mem_ab_len = static_cast<std::uint32_t>(ab.size());
  pc.mem_ba = ba.data();
  pc.mem_ba_len = static_cast<std::uint32_t>(ba.size());
  tpp_link_transport_ops oa = {}, ob = {};
  if (tpp_host_pair_init(&pair, &pc) != TPP_LINK_OK ||
      tpp_host_pair_ops(&pair, 0, &oa) != TPP_LINK_OK ||
      tpp_host_pair_ops(&pair, 1, &ob) != TPP_LINK_OK) {
    return res;
  }
  Run r;
  r.size = c.message;
  r.a.Init(oa, &r, nullptr);
  r.b.Init(ob, &r, &Run::OnMessage);
  if (!r.a.ok || !r.b.ok || !r.Open()) {
    return res;
  }
  (void)r.Phase(std::max<std::uint32_t>(messages / 10U, 10U), c.acknowledged);  // warm-up
  r.recording = true;
  r.lat.reserve(messages);
  const double secs = r.Phase(messages, c.acknowledged);
  res.ok = !r.bad && r.delivered == messages && r.lat.size() == messages;
  res.messages = messages;
  res.msgs_per_s = messages / secs;
  res.mb_per_s = static_cast<double>(messages) * c.message / 1e6 / secs;
  double sum = 0;
  for (const double v : r.lat) {
    sum += v;
  }
  std::sort(r.lat.begin(), r.lat.end());
  if (!r.lat.empty()) {
    res.mean_us = sum / static_cast<double>(r.lat.size());
    res.median_us = r.lat[r.lat.size() / 2];
    res.p99_us =
        r.lat[std::min(r.lat.size() - 1, static_cast<std::size_t>(
                                             static_cast<double>(r.lat.size()) * 0.99))];
  }
  return res;
}

}  // namespace tpp_bench
