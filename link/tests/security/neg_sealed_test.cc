// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/neg_sealed_test.cc SEALED packets of an open session when something is wrong (spec.md section 3.7): a copy, a different order, any changed byte, a plain packet, and a packet that arrives alone.
 * The state of the receiver does not move for a packet that is not accepted. These are tests of the code; they do not show that the design is secure. @ingroup link_tests */
#include <gtest/gtest.h>

#include "pair.h"

using namespace tpp_sec;

namespace {

// An open pair whose units from B are held back by the hook while hold is true: held units are put in held, in order.
struct Held {
    Pair p;
    bool hold = false;
    std::vector<Unit> held;
    Held() {
        p.hook = [this](int f, Unit &u) {
            if (hold && f == 1 && is_sealed(u)) {
                held.push_back(u);
                return false;
            }
            return true;
        };
        p.up();
    }
    void deliver(const Unit &u) { (void)tpp_link_receive(p.a.link, u.data(), static_cast<uint32_t>(u.size()), p.now); }
};

TEST(NegSealed, ACopyIsDroppedAsReplay) {
    Held h;
    ASSERT_TRUE(h.p.open());
    h.hold = true;
    ASSERT_EQ(h.p.b.publish({7}, 0, h.p.now), TPP_LINK_OK);
    h.p.pump();
    ASSERT_EQ(h.held.size(), 1u);
    h.deliver(h.held[0]);
    EXPECT_EQ(h.p.a.messages.size(), 1u);
    h.deliver(h.held[0]);
    h.deliver(h.held[0]);
    EXPECT_EQ(h.p.a.messages.size(), 1u);
    EXPECT_EQ(h.p.a.counters().replay, 2u);
}

TEST(NegSealed, ReorderedPacketsAreTakenOnceEach) {
    Held h;
    ASSERT_TRUE(h.p.open());
    h.hold = true;
    ASSERT_EQ(h.p.b.publish({1}, 0, h.p.now), TPP_LINK_OK);
    ASSERT_EQ(h.p.b.publish({2}, 0, h.p.now), TPP_LINK_OK);
    h.p.pump();
    ASSERT_EQ(h.held.size(), 2u);
    h.deliver(h.held[1]);
    h.deliver(h.held[0]);  // both pass the replay window; the best-effort message that is behind is dropped by the sequence rule of section 5.2, not by the window
    EXPECT_EQ(h.p.a.messages.size(), 1u);
    EXPECT_EQ(h.p.a.counters().replay, 0u);
    h.deliver(h.held[0]);
    h.deliver(h.held[1]);
    EXPECT_EQ(h.p.a.messages.size(), 1u);
    EXPECT_EQ(h.p.a.counters().replay, 2u);
}

TEST(NegSealed, AnyChangedByteIsNotAcceptedAndLeavesTheWindowAlone) {
    Held h;
    ASSERT_TRUE(h.p.open());
    h.hold = true;
    ASSERT_EQ(h.p.b.publish({1, 2, 3}, 0, h.p.now), TPP_LINK_OK);
    h.p.pump();
    ASSERT_EQ(h.held.size(), 1u);
    const Unit good = h.held[0];
    for (size_t i = 0; i < good.size(); i++) {
        Unit bad = good;
        bad[i] ^= 0x01;
        h.deliver(bad);
        EXPECT_EQ(h.p.a.messages.size(), 0u) << "byte " << i;
        EXPECT_TRUE(tpp_link_get_state(h.p.a.link) == TPP_LINK_STATE_OPEN) << "byte " << i;
    }
    Unit cut(good.begin(), good.begin() + 20);  // shorter than the 24 bytes of the smallest SEALED packet
    h.deliver(cut);
    EXPECT_EQ(h.p.a.messages.size(), 0u);
    h.deliver(good);  // the genuine packet is still accepted: the failed ones moved nothing
    EXPECT_EQ(h.p.a.messages.size(), 1u);
    EXPECT_EQ(h.p.a.counters().replay, 0u);
    EXPECT_GE(h.p.a.counters().auth, 1u);
}

TEST(NegSealed, APlainPacketOfAKeyedSideIsDroppedAndCounted) {
    Held h;
    ASSERT_TRUE(h.p.open());
    const uint32_t before = h.p.a.counters().plain;
    const Unit plain_ping = {0x12, 0x01, 0x05};   // DATA, ACKREQ, channel 0 kind 1 (PING), seq 5, as a plain packet
    const Unit plain_ack = {0x20, 0x00, 0x00};   // a final ACK of channel 0
    const Unit plain_data = {0x12, 0x10, 0x00, 0x20, 0x01, 0x07};  // channel 1 DATA
    for (const Unit &u : {plain_ping, plain_ack, plain_data}) {
        h.deliver(u);
    }
    EXPECT_EQ(h.p.a.counters().plain, before + 3u);
    EXPECT_EQ(h.p.a.messages.size(), 0u);
    EXPECT_TRUE(h.p.open());
}

TEST(NegSealed, ASealedPacketBeforeTheKeysIsNoKeys) {
    Pair p;
    p.up();
    ASSERT_TRUE(p.open());
    Pair q;  // A is ESTABLISHED and not keyed: the SECURE messages of the pair never get through
    q.hook = [](int, Unit &u) { return !is_secure(u); };
    q.up();
    ASSERT_TRUE(tpp_link_get_state(q.a.link) == TPP_LINK_STATE_ESTABLISHED);
    const Unit sealed = [&] {
        for (const auto &e : p.log) {
            if (is_sealed(e.second)) {
                return e.second;
            }
        }
        return Unit();
    }();
    ASSERT_FALSE(sealed.empty());
    (void)tpp_link_receive(q.a.link, sealed.data(), static_cast<uint32_t>(sealed.size()), 0);
    EXPECT_EQ(q.a.counters().no_keys, 1u);
    EXPECT_EQ(q.a.counters().auth, 0u);
}

TEST(NegSealed, ASealedPacketOfAnotherSessionIsNotAccepted) {
    Pair first;  // the same keys and the same ephemeral keys, but the nonces are the others: another prologue
    first.up();
    ASSERT_TRUE(first.open());
    Pair second;
    second.a.key = first.a.key;
    second.hook = [](int, Unit &) { return true; };
    second.up();
    ASSERT_TRUE(second.open());
    const size_t before = second.a.messages.size();
    for (const auto &e : first.log) {
        if (e.first == 1 && is_sealed(e.second)) {  // what B sent in the first session, taken to the second
            (void)tpp_link_receive(second.a.link, e.second.data(), static_cast<uint32_t>(e.second.size()), second.now);
        }
    }
    EXPECT_EQ(second.a.messages.size(), before);
}

}  // namespace
