/** @file link/tests/hub/wire_test.cc Two real links over a wire in memory: the device end has a hub with two services, the host end is a plain link. An id that no attached service takes is answered
 * UNKNOWN_ID on the wire (the status UNIMPLEMENTED at the caller), messages and requests reach their owners whatever the order of attach, and the events of the core
 * reach every service and the hook of the application once each, the hook last. @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "link/drivers/memory/connect.h"
#include "link/tests/hub/rig.h"
#include "link/tests/support/counters.h"
#include "link/tests/support/features.h"
#include "link/tests/support/support.h"

namespace {

using hubtest::Fake;
using hubtest::Table;

constexpr std::uint32_t kMtu = 244;

// What the host learned of a publish or a call: its status and the bytes of the reply.
struct Outcome {
  bool done = false;
  std::uint32_t status = 99;
  std::vector<std::uint8_t> payload;
};

void OnResult(void* user, const tpp_link_result* r) {
  Outcome* o = static_cast<Outcome*>(user);
  o->done = true;
  o->status = r->status;
  if (r->payload != nullptr) o->payload.assign(r->payload, r->payload + r->payload_len);
}

// The device end (a hub with two services, attached in the order s2, s1) and the host end, joined by a wire.
class Ends {
 public:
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
    tpp_link_config host = dev;  // the same table, no callbacks: the host only asks
    host.user = nullptr;
    host.on_message = nullptr;
    host.on_request = nullptr;
    host.on_event = nullptr;
    host.on_item = nullptr;
    host.on_ritem = nullptr;
    const std::uint32_t bytes = tpp_link_conn_memory_size(&dev);  // the same for both ends: they differ in callbacks only
    mem_dev.assign(bytes / 8U + 1U, 0U);
    mem_host.assign(bytes / 8U + 1U, 0U);
    EXPECT_EQ(tpp_link_memory_connect(&dev_conn, &wire, 0, nullptr, &dev, mem_dev.data(), bytes), TPP_LINK_OK);
    EXPECT_EQ(tpp_link_memory_connect(&host_conn, &wire, 1, nullptr, &host, mem_host.data(), bytes), TPP_LINK_OK);
  }
  // Closes both ends (harmless when a test did).
  ~Ends() {
    tpp_link_conn_close(&host_conn);
    tpp_link_conn_close(&dev_conn);
  }
  // Steps both ends and polls the hub for n milliseconds of virtual time.
  void Run(std::uint32_t n) {
    for (std::uint32_t i = 0; i < n; i++, now++) {
      tpp_link_conn_step(&dev_conn, now, nullptr);
      tpp_link_hub_poll(&hub, now);
      tpp_link_conn_step(&host_conn, now, nullptr);
    }
  }
  // The host publishes (acknowledged) the id.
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
  // The host calls the id.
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
  // A counter of the device link; 0 when the core keeps none (TPP_LINK_COUNTERS=0).
  std::uint32_t Count(std::uint32_t tpp_link_counters::*field) {
    tpp_link_counters c = {};
    c.struct_size = sizeof c;
    c.abi_version = TPP_LINK_ABI_VERSION;
    return tpp_link_get_counters(tpp_link_conn_link(&dev_conn), &c) == TPP_LINK_OK ? c.*field : 0U;
  }
  static void Hook(void* user, const tpp_link_event* e) { static_cast<Ends*>(user)->log.push_back("hook:" + std::to_string(e->code)); }
  hubtest::Log log;
  tpp_link_hub hub = {};
  tpp_link_table table = Table();
  Fake s1, s2;
  tpp_host_pair wire = {};
  std::uint8_t ab[TPP_HOST_QUEUE_MEM(8, kMtu)] = {}, ba[TPP_HOST_QUEUE_MEM(8, kMtu)] = {};
  std::vector<std::uint64_t> mem_dev, mem_host;  // the memory of the two links, in words: aligned to 8
  tpp_link_conn dev_conn = {}, host_conn = {};
  std::uint64_t now = 100;
};

TEST(HubWire, AMessageReachesItsOwnerAndAnIdOfNoServiceIsUnknownIdOnTheWire) {
  Outcome one, two, none;  // before the ends: a call still open when they close ends UNAVAILABLE and writes its outcome
  Ends e;
  e.Run(50);
  ASSERT_EQ(tpp_link_get_state(tpp_link_conn_link(&e.host_conn)), static_cast<std::uint32_t>(TPP_LINK_STATE_OPEN));
  e.Publish(32, &one);
  e.Publish(34, &two);
  e.Publish(37, &none);  // the sixth id of the table: a removed one, no service has it
  EXPECT_TRUE(one.done);
  EXPECT_EQ(one.status, 0U);
  EXPECT_EQ(two.status, 0U);
  EXPECT_EQ(none.status, static_cast<std::uint32_t>(TPP_LINK_STATUS_UNIMPLEMENTED));  // UNKNOWN_ID on the wire is UNIMPLEMENTED for the caller
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_unknown_id), tpp_test::kCountersBuilt ? 1U : 0U);  // the ACK status is UNKNOWN_ID, not NO_HANDLER or MALFORMED
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_no_handler) + e.Count(&tpp_link_counters::refused_malformed), 0U);
  EXPECT_EQ(e.s1.model.got, (std::vector<std::uint32_t>{32}));
  EXPECT_EQ(e.s2.model.got, (std::vector<std::uint32_t>{34}));
  EXPECT_EQ(e.s1.model.asked, (std::vector<std::uint32_t>{32, 37}));  // s2 is first in the list: it takes 34, so s1 was not asked
  EXPECT_EQ(e.s2.model.asked, (std::vector<std::uint32_t>{32, 34, 37}));
}

TEST(HubWire, ARequestReachesItsOwnerWhichRepliesLaterAndAnUnknownIdIsUnimplemented) {
  TPP_SKIP_WITHOUT_CALLS();
  Outcome served, other, none;  // before the ends: a call still open when they close ends UNAVAILABLE and writes its outcome
  Ends e;
  e.Run(50);
  e.Call(33, &served);
  ASSERT_EQ(e.s1.model.got.size(), 1U);  // the call id of the request
  const std::uint8_t body = 0xAB;
  ASSERT_EQ(tpp_link_reply(tpp_link_conn_link(&e.dev_conn), e.s1.model.got[0], 0, &body, 1, e.now), TPP_LINK_OK);
  e.Run(20);
  e.Call(35, &other);
  e.Call(37, &none);
  EXPECT_TRUE(served.done);
  EXPECT_EQ(served.status, 0U);
  EXPECT_EQ(served.payload, (std::vector<std::uint8_t>{0xAB}));
  EXPECT_FALSE(other.done);  // reached s2, which has not replied: the call is still open
  ASSERT_EQ(e.s2.model.got.size(), 1U);
  ASSERT_EQ(tpp_link_reply(tpp_link_conn_link(&e.dev_conn), e.s2.model.got[0], 0, nullptr, 0, e.now), TPP_LINK_OK);
  e.Run(20);
  EXPECT_TRUE(other.done);
  EXPECT_EQ(other.status, 0U);
  EXPECT_EQ(none.status, static_cast<std::uint32_t>(TPP_LINK_STATUS_UNIMPLEMENTED));
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_unknown_id), tpp_test::kCountersBuilt ? 1U : 0U);
  EXPECT_EQ(e.Count(&tpp_link_counters::refused_no_handler), 0U);
}

TEST(HubWire, TheEventsOfTheCoreReachEveryServiceAndTheHookOnceEachTheHookLast) {
  Ends e;
  e.Run(50);
  tpp_link_conn_close(&e.host_conn);  // the CLOSE reaches the device: EV_LOST
  e.Run(20);
  const auto count = [&](const std::string& what) { return std::count(e.log.begin(), e.log.end(), what); };
  EXPECT_EQ(count("s2:1"), 1);  // OPEN
  EXPECT_EQ(count("s1:1"), 1);
  EXPECT_EQ(count("hook:1"), 1);
  EXPECT_EQ(count("s2:2"), 1);  // LOST
  EXPECT_EQ(count("s1:2"), 1);
  EXPECT_EQ(count("hook:2"), 1);
  for (const char* code : {"1", "2"}) {  // service s2, then s1, then the hook: three entries in a row
    const auto hook = std::find(e.log.begin(), e.log.end(), std::string("hook:") + code);
    ASSERT_GE(hook - e.log.begin(), 2);
    EXPECT_EQ(*(hook - 1), std::string("s1:") + code);
    EXPECT_EQ(*(hook - 2), std::string("s2:") + code);
  }
}

}  // namespace
