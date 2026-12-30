// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/repro_cancel.cc Reproduction of a finding of the soak (seeds
 * 129, 1249, 1004, 1220, 1368 of the harsh profile, calls on): a call whose deadline
 * passed while its REQUEST had its final ACK OK leaves a CANCEL waiting for the channel's
 * in-flight position; when the next call of the same channel, held in BusyWait by the
 * callee's full call table, then expires and is dropped, the CANCEL is never sent and the
 * channel answers WOULD_BLOCK for ever, with no timer left (spec.md sections 6.6
 * and 7.4). Exit 0: fixed; 1: the channel stayed blocked. @ingroup link_tests */
#include <cstdint>
#include <cstdio>
#include <vector>

#include "link/drivers/memory/pair.h"
#include "link/drivers/shared/pump.h"
#include "tpp/link.h"

namespace {
/// One end of the repro: link, pump, buffers and what the callbacks saw.
struct End {
  /// The callee's handler: takes the call and never replies.
  static std::int32_t OnRequest(void* u, const tpp_link_request* r) {
    ++static_cast<End*>(u)->requests;
    (void)r;
    return TPP_LINK_OK;
  }
  /// Counts the events of interest.
  static void OnEvent(void* u, const tpp_link_event* e) {
    End* s = static_cast<End*>(u);
    s->can_send += e->code == TPP_LINK_EV_CAN_SEND ? 1U : 0U;
    s->lost += e->code == TPP_LINK_EV_LOST ? 1U : 0U;
  }
  /// The result of a call.
  static void OnResult(void* u, const tpp_link_result* r) {
    static_cast<End*>(u)->status_log.push_back(r->status);
  }
  /// Builds the link (max_calls entries in each table) over ops.
  void Init(const tpp_link_transport_ops& ops, std::uint32_t max_calls) {
    cfg.struct_size = sizeof(cfg);
    cfg.abi_version = TPP_LINK_ABI_VERSION;
    cfg.codecs = &codec;
    cfg.codecs_len = 1;
    cfg.transport_flags = ops.flags;
    cfg.mtu = ops.mtu;
    cfg.max_packet = ops.mtu;
    cfg.channels = 2;
    cfg.max_message = 64;
    cfg.max_calls = max_calls;
    cfg.names_count = 1;
    cfg.names_digest = 0x1234U;
    cfg.user = this;
    cfg.on_request = &End::OnRequest;
    cfg.on_event = &End::OnEvent;
    mem.assign(tpp_link_state_size(&cfg) / 8U + 2U, 0U);
    tx.assign(tpp_link_wire_unit_size(&cfg) + 8U, 0U);
    rx.assign(ops.mtu + 8U, 0U);
    ops_copy = ops;
    tpp_host_pump_config pc = {};
    pc.ops = &ops_copy;
    pc.tx_buf = tx.data();
    pc.tx_cap = static_cast<std::uint32_t>(tx.size());
    pc.rx_buf = rx.data();
    pc.rx_cap = static_cast<std::uint32_t>(rx.size());
    ok = tpp_link_init(mem.data(), static_cast<std::uint32_t>(mem.size() * 8U), &cfg,
                       &link) == TPP_LINK_OK;
    pc.link = link;
    ok = ok && tpp_host_pump_init(&pump, &pc) == TPP_LINK_OK;
  }
  /// Starts a call of one byte on channel 1 with the given deadline.
  std::int32_t Call(std::uint32_t deadline_ms, std::uint64_t now) {
    static const std::uint8_t kByte = 7;
    tpp_link_call_args a = {};
    a.struct_size = sizeof(a);
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = &kByte;
    a.payload_len = 1;
    a.user = this;
    a.on_result = &End::OnResult;
    a.channel = 1;
    a.id = 32;
    a.deadline_ms = deadline_ms;
    std::uint32_t id = 0;
    return tpp_link_call(link, &a, &id, now);
  }
  /// The link.
  tpp_link* link = nullptr;
  /// Its configuration.
  tpp_link_config cfg = {};
  /// The codec list.
  std::uint8_t codec = TPP_LINK_CODEC_RAW;
  /// The ops the pump copied.
  tpp_link_transport_ops ops_copy = {};
  /// The pump.
  tpp_host_pump pump = {};
  /// Memory and buffers.
  std::vector<std::uint64_t> mem;
  /// Transmit buffer.
  std::vector<std::uint8_t> tx;
  /// Receive buffer.
  std::vector<std::uint8_t> rx;
  /// Requests delivered, CAN_SEND and LOST events, results of calls.
  std::uint32_t requests = 0, can_send = 0, lost = 0;
  /// Statuses of the calls that completed, in order.
  std::vector<std::uint32_t> status_log;
  /// True when initialised.
  bool ok = false;
};
}  // namespace

/// Runs the reproduction on a pair of links (any argument leaves out call Y); 0 when the
/// publish after the deadlines is taken, 1 when it is refused, 2 on a setup error.
int main(
    int argc,
    char**) {  // any argument: skip call Y, to show that X alone is cancelled normally
  std::vector<std::uint8_t> ab(static_cast<std::size_t>(TPP_HOST_QUEUE_MEM(64, 244))),
      ba(ab.size());
  tpp_host_pair pair = {};
  tpp_host_pair_config pc = {};
  pc.mtu = 244;
  pc.flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED |
             TPP_LINK_T_RELIABLE;
  pc.mem_ab = ab.data();
  pc.mem_ab_len = static_cast<std::uint32_t>(ab.size());
  pc.mem_ba = ba.data();
  pc.mem_ba_len = static_cast<std::uint32_t>(ba.size());
  tpp_link_transport_ops oa = {}, ob = {};
  End a, b;
  if (tpp_host_pair_init(&pair, &pc) != 0 || tpp_host_pair_ops(&pair, 0, &oa) != 0 ||
      tpp_host_pair_ops(&pair, 1, &ob) != 0) {
    return 2;
  }
  a.Init(oa, 4);
  b.Init(ob,
         1);  // the callee serves one call at a time: a second REQUEST is answered BUSY
  if (!a.ok || !b.ok) {
    return 2;
  }
  std::uint64_t now = 1000;
  (void)tpp_link_transport_up(a.link, 0x1111U, now);
  (void)tpp_link_transport_up(b.link, 0x2222U, now);
  std::uint64_t call_x = 0, end = 0;
  bool done_x = false;
  for (; now < 1000 + 60000; ++now) {
    for (int round = 0; round < 8; ++round) {  // settle: the pair moves units at once
      (void)tpp_host_pump_step(&a.pump, now);
      (void)tpp_host_pump_step(&b.pump, now);
    }
    if (tpp_link_get_state(a.link) == TPP_LINK_STATE_OPEN &&
        tpp_link_get_state(b.link) == TPP_LINK_STATE_OPEN) {
      if (call_x == 0U) {  // X: delivered at once, never answered, deadline 2,000 ms
        call_x = now;
        std::printf("t=%llu: call X (deadline 2000 ms) -> %d\n",
                    static_cast<unsigned long long>(now), a.Call(2000, now));
      } else if (!done_x && argc == 1 &&
                 now == call_x + 1000U) {  // Y: the callee is full, so Y waits in
                                           // BusyWait; its deadline falls inside a wait
        done_x = true;
        std::printf("t=%llu: call Y (deadline 1300 ms) -> %d\n",
                    static_cast<unsigned long long>(now), a.Call(1300, now));
      }
    }
    if (now == call_x + 22000U) {
      break;
    }
  }
  end = now;
  std::printf("t=%llu: results of A's calls: ", static_cast<unsigned long long>(end));
  for (std::uint32_t s : a.status_log) {
    std::printf("%u ", s);
  }
  std::printf(
      "(4 = DEADLINE_EXCEEDED); B's handler ran %u times; A can_send events %u; sessions "
      "lost %u\n",
      b.requests, a.can_send, a.lost);
  tpp_link_publish_args pa = {};
  static const std::uint8_t kByte = 1;
  pa.struct_size = sizeof(pa);
  pa.abi_version = TPP_LINK_ABI_VERSION;
  pa.payload = &kByte;
  pa.payload_len = 1;
  pa.channel = 1;
  pa.id = 32;
  pa.flags = TPP_LINK_PUB_ACK;
  const std::int32_t rc = tpp_link_publish(a.link, &pa, now);
  std::printf(
      "acknowledged publish on channel 1, 20 s after the deadlines: %d (%s); next "
      "deadline of A: %llu\n",
      rc,
      rc == TPP_LINK_OK ? "fine" : "WOULD_BLOCK for ever: the CANCEL of X was never sent",
      static_cast<unsigned long long>(tpp_link_next_deadline(a.link)));
  return rc == TPP_LINK_OK ? 0 : 1;
}
