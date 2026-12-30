// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/hub/wire_rig.h The helpers of wire_test.cc: the outcome of a publish or a call of the host, and the two ends: a hub with two services on the device, a host link, joined by a wire. @ingroup link_tests */
#ifndef TPP_LINK_TESTS_HUB_WIRE_RIG_H_
#define TPP_LINK_TESTS_HUB_WIRE_RIG_H_

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "link/drivers/memory/connect.h"
#include "link/tests/hub/rig.h"
#include "link/tests/support/counters.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"

using hubtest::Fake;   ///< A service of the hub that writes down what it did.
using hubtest::Table;  ///< The handler table of the hub.

constexpr std::uint32_t kMtu = 244;  ///< The unit size of the wire.

/// What the host learned of a publish or a call: its status and the bytes of the reply.
struct Outcome {
  bool done = false;                  ///< True once the result came.
  std::uint32_t status = 99;          ///< The status of the result.
  std::vector<std::uint8_t> payload;  ///< The bytes of the reply.
};

/// Records a result in the Outcome that user points to. @param user the Outcome @param r the result
inline void OnResult(void* user, const tpp_link_result* r) {
  Outcome* o = static_cast<Outcome*>(user);
  o->done = true;
  o->status = r->status;
  if (r->payload != nullptr) {
    o->payload.assign(r->payload, r->payload + r->payload_len);
  }
}

/// The device end (a hub with two services, attached in the order s2, s1) and the host end, joined by a wire.
class Ends {
 public:
  /// Joins the two ends and attaches the two services.
  Ends() : s1("s1", &log), s2("s2", &log) {
    tpp_host_pair_config pc = {};
    pc.mtu = kMtu;
    pc.flags = TPP_LINK_T_BOUNDARIES;
    pc.mem_ab = ab;
    pc.mem_ab_len = sizeof ab;
    pc.mem_ba = ba;
    pc.mem_ba_len = sizeof ba;
    EXPECT_EQ(tpp_host_pair_init(&wire, &pc), TPP_LINK_OK);
    s1.model.messages = {32};
    s1.model.requests = {33};
    s2.model.messages = {34};
    s2.model.requests = {35};
    EXPECT_EQ(tpp_link_hub_on_event(&hub, Hook, this), TPP_LINK_OK);
    EXPECT_EQ(s2.Attach(hub, table), TPP_LINK_OK);
    EXPECT_EQ(s1.Attach(hub, table), TPP_LINK_OK);
    tpp_link_config dev = tpp_test::Config(0);
    dev.mtu = kMtu;
    dev.channels = 3;
    EXPECT_EQ(tpp_link_hub_fill(&hub, &dev), TPP_LINK_OK);
    tpp_link_config host = dev;  ///< the same table, no callbacks: the host only asks
    host.user = nullptr;
    host.on_message = nullptr;
    host.on_request = nullptr;
    host.on_event = nullptr;
    host.on_item = nullptr;
    host.on_ritem = nullptr;
    const std::uint32_t bytes = tpp_link_conn_memory_size(&dev);  ///< the same for both ends: they differ in callbacks only
    mem_dev.assign(bytes / 8U + 1U, 0U);
    mem_host.assign(bytes / 8U + 1U, 0U);
    EXPECT_EQ(tpp_link_memory_connect(&dev_conn, &wire, 0, nullptr, &dev, mem_dev.data(), bytes), TPP_LINK_OK);
    EXPECT_EQ(tpp_link_memory_connect(&host_conn, &wire, 1, nullptr, &host, mem_host.data(), bytes), TPP_LINK_OK);
  }
  /// Closes both ends (harmless when a test did).
  ~Ends() {
    tpp_link_conn_close(&host_conn);
    tpp_link_conn_close(&dev_conn);
  }
  /// Steps both ends and polls the hub for n milliseconds of virtual time.
  void Run(std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; i++, now++) {
      tpp_link_conn_step(&dev_conn, now, nullptr);
      tpp_link_hub_poll(&hub, now);
      tpp_link_conn_step(&host_conn, now, nullptr);
    }
  }
  /// The host publishes (acknowledged) the id.
  void Publish(std::uint32_t id, Outcome* out) {
    const std::uint8_t byte = 7;
    tpp_link_publish_args a = {};
    a.struct_size = sizeof a;
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.payload = &byte;
    a.payload_len = 1;
    a.channel = 1;
    a.id = id;
    a.flags = TPP_LINK_PUB_ACK;
    a.user = out;
    a.on_result = OnResult;
    ASSERT_EQ(tpp_link_publish(tpp_link_conn_link(&host_conn), &a, now), TPP_LINK_OK);
    Run(20);
  }
  /// The host calls the id.
  void Call(std::uint32_t id, Outcome* out) {
    tpp_link_call_args a = {};
    a.struct_size = sizeof a;
    a.abi_version = TPP_LINK_ABI_VERSION;
    a.channel = 1;
    a.id = id;
    a.deadline_ms = 1000;
    a.user = out;
    a.on_result = OnResult;
    std::uint32_t call_id = 0;
    ASSERT_EQ(tpp_link_call(tpp_link_conn_link(&host_conn), &a, &call_id, now), TPP_LINK_OK);
    Run(20);
  }
  /// A counter of the device link; 0 when the core keeps none (TPP_LINK_COUNTERS=0).
  std::uint32_t Count(std::uint32_t tpp_link_counters::* field) {
    tpp_link_counters c = {};
    c.struct_size = sizeof c;
    c.abi_version = TPP_LINK_ABI_VERSION;
    return tpp_link_get_counters(tpp_link_conn_link(&dev_conn), &c) == TPP_LINK_OK ? c.*field : 0U;
  }
  /// Logs each event of the hub. @param user the Ends @param e the event
  static void Hook(void* user, const tpp_link_event* e) {
    static_cast<Ends*>(user)->log.push_back("hook:" + std::to_string(e->code));
  }
  hubtest::Log log;                                                                         ///< What the services and the hub did, in order.
  tpp_link_hub hub = {};                                                                    ///< The hub of the device.
  tpp_link_table table = Table();                                                           ///< The handler table of the device.
  Fake s1, s2;                                                                              ///< The two services.
  tpp_host_pair wire = {};                                                                  ///< The wire between the ends.
  std::uint8_t ab[TPP_HOST_QUEUE_MEM(8, kMtu)] = {}, ba[TPP_HOST_QUEUE_MEM(8, kMtu)] = {};  ///< The queues of the wire, one per direction.
  std::vector<std::uint64_t> mem_dev, mem_host;                                             ///< the memory of the two links, in words: aligned to 8
  tpp_link_conn dev_conn = {}, host_conn = {};                                              ///< The connections of the device and of the host.
  std::uint64_t now = 100;                                                                  ///< The virtual time, in ms.
};

#endif  // TPP_LINK_TESTS_HUB_WIRE_RIG_H_
