// The two hooks of a conn (api.md section 7.1), with the scripted driver of hooks_script.h: no hooks, wait, a bad table.
#include "gtest/gtest.h"
#include "link/drivers/conn/hooks_script.h"

namespace {

using namespace hooks_test;  // NOLINT: the test names of the scripted driver

TEST(ConnHooks, WithoutHooksNothingChanges) {
  for (const tpp_link_conn_hooks* hooks : {static_cast<const tpp_link_conn_hooks*>(nullptr), &kWaitOnly}) {  // none, or no events: up at the first step
    Rig rig(hooks);
    rig.script.Event(TPP_LINK_CONN_DOWN);  // never asked for
    EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
    std::uint64_t next = 0;
    EXPECT_EQ(tpp_link_conn_step(&rig.conn, 500, &next), TPP_LINK_OK);
    EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
    EXPECT_EQ(rig.script.event_calls, 0);
    EXPECT_EQ(rig.script.nonce_calls, 1U);
    ASSERT_FALSE(rig.script.sent.empty());
    EXPECT_EQ(HelloNonce(rig.script.sent[0]), 1000U);
    EXPECT_EQ(rig.Mtu(), 244U);  // the unit size of the configuration
    EXPECT_EQ(tpp_link_conn_step(&rig.conn, 501, nullptr), TPP_LINK_OK);
    EXPECT_EQ(rig.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
    EXPECT_EQ(rig.script.nonce_calls, 1U);
  }
}

TEST(ConnHooks, WaitWithoutAWaitHookIsUnsupportedAndSleepsNot) {
  Rig none(nullptr);
  EXPECT_EQ(tpp_link_conn_wait(&none.conn, 99), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(none.script.wait_calls, 0);
  tpp_link_conn_hooks events_only = kBoth;
  events_only.wait = nullptr;
  Rig no_wait(&events_only);
  EXPECT_EQ(tpp_link_conn_wait(&no_wait.conn, 99), TPP_LINK_E_UNSUPPORTED);
  tpp_link_conn empty = {};
  EXPECT_EQ(tpp_link_conn_wait(&empty, 99), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_conn_wait(nullptr, 99), TPP_LINK_E_INVALID_ARGUMENT);
}

TEST(ConnHooks, WaitGivesTheTimeToTheHookAndItsResultBack) {
  Rig rig(&kBoth);
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 12345), TPP_LINK_OK);
  EXPECT_EQ(rig.script.last_wait, 12345U);
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, UINT64_MAX), TPP_LINK_OK);
  EXPECT_EQ(rig.script.last_wait, UINT64_MAX);
  rig.script.wait_result = TPP_LINK_E_IO;
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 1), TPP_LINK_E_IO);
  EXPECT_EQ(rig.script.wait_calls, 3);
  Rig wait_only(&kWaitOnly);  // a wait hook alone works too
  EXPECT_EQ(tpp_link_conn_wait(&wait_only.conn, 7), TPP_LINK_OK);
  EXPECT_EQ(wait_only.script.last_wait, 7U);
}

TEST(ConnHooks, ABadTableLeavesTheConnWithoutHooks) {
  Rig rig(&kBoth);
  tpp_link_conn_hook(&rig.conn, nullptr);
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 1), TPP_LINK_E_UNSUPPORTED);
  tpp_link_conn_hooks small = kBoth;
  small.struct_size = 8;
  tpp_link_conn_hook(&rig.conn, &small);
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 1), TPP_LINK_E_UNSUPPORTED);
  tpp_link_conn_hooks other = kBoth;
  other.abi_version = 0x00020000U;
  tpp_link_conn_hook(&rig.conn, &other);
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 1), TPP_LINK_E_UNSUPPORTED);
  tpp_link_conn_hook(&rig.conn, &kBoth);
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 1), TPP_LINK_OK);
  tpp_link_conn empty = {};
  tpp_link_conn_hook(&empty, &kBoth);  // an empty conn takes none
  tpp_link_conn_hook(nullptr, &kBoth);
  EXPECT_EQ(empty.hooks, nullptr);
  tpp_link_conn_close(&rig.conn);  // closing drops them
  EXPECT_EQ(tpp_link_conn_wait(&rig.conn, 1), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
