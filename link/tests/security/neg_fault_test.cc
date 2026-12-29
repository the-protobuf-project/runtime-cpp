// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/neg_fault_test.cc The failure of the crypto interface after the handshake and one failing operation at a time (spec.md section 10.3, "Failure of the crypto interface"): a failed seal loses the
 * session with the cause SECURITY, a failed open that is not a failed tag is dropped as AUTH, and a sweep over every operation of the handshake. These are tests of the code; they do not
 * show that the design is secure. @ingroup link_tests */
#include "neg_failure.h"

using namespace tpp_sec;

namespace {

// A held SEALED packet of B for A, from an open pair.
struct Open {
    Pair p;
    Unit held;
    Open() {
        p.up();
        p.hook = [this](int f, Unit &u) {
            if (f == 1 && is_sealed(u) && held.empty()) {
                held = u;
                return false;
            }
            return true;
        };
    }
};

TEST(NegFailure, AFailedSealLosesTheSessionAndSendsNothing) {
    Pair p;
    p.up();
    ASSERT_TRUE(p.open());
    const size_t sent = p.log.size();
    p.b.crypto.seal_rc = TPP_LINK_CRYPTO_E_FAIL;
    ASSERT_EQ(p.b.publish({1, 2}, 0, p.now), TPP_LINK_OK);
    p.pump();
    EXPECT_EQ(p.log.size(), sent);  // no packet was taken for it: nothing went out, plain or sealed
    EXPECT_EQ(p.b.count(TPP_LINK_EV_LOST, TPP_LINK_LOST_SECURITY), 1);
    EXPECT_TRUE(tpp_link_get_state(p.b.link) != TPP_LINK_STATE_OPEN);
    p.b.crypto.seal_rc = 0;  // the next session runs a new handshake
    p.b.crypto.push(alice());
    p.a.crypto.push(bob());
    for (int i = 0; i < 6 && !p.open(); i++) {
        p.advance(5000);
    }
    EXPECT_TRUE(p.open());
    EXPECT_EQ(p.leaks(0) + p.leaks(1), 0);
}

TEST(NegFailure, AFailedOpenThatIsNotAFailedTagIsDroppedAsAuthAndNotMarked) {
    Open o;
    ASSERT_TRUE(o.p.open());
    ASSERT_EQ(o.p.b.publish({9}, 0, o.p.now), TPP_LINK_OK);
    o.p.pump();
    ASSERT_FALSE(o.held.empty());
    o.p.a.crypto.open_rc = TPP_LINK_CRYPTO_E_FAIL;
    (void)tpp_link_receive(o.p.a.link, o.held.data(), static_cast<uint32_t>(o.held.size()), o.p.now);
    EXPECT_EQ(o.p.a.counters().auth, 1u);
    EXPECT_EQ(o.p.a.counters().replay, 0u);
    EXPECT_EQ(o.p.a.messages.size(), 0u);
    EXPECT_TRUE(tpp_link_get_state(o.p.a.link) == TPP_LINK_STATE_OPEN);
    o.p.a.crypto.open_rc = 0;  // the counter was not marked: the same packet is accepted now
    (void)tpp_link_receive(o.p.a.link, o.held.data(), static_cast<uint32_t>(o.held.size()), o.p.now);
    EXPECT_EQ(o.p.a.messages.size(), 1u);
    EXPECT_EQ(o.p.a.counters().replay, 0u);
}

// One operation of the library fails, whichever it is, at either side: the session never opens plain, never says AUTH, and the failing side refuses, loses the session or drops.
TEST(NegFailure, EveryOperationThatFailsOnceIsAFaultNeverAnAuthFailureAndNeverPlain) {
    for (int side = 0; side < 2; side++) {
        Pair ref;
        ref.up();
        ASSERT_TRUE(ref.open());
        const unsigned total = (side == 0 ? ref.a : ref.b).crypto.ops;
        ASSERT_GT(total, 20u);
        for (unsigned k = 1; k <= total; k++) {
            Pair p;
            Side &f = side == 0 ? p.a : p.b;
            f.crypto.fail_at = k;
            p.up();
            const std::string at = "side " + std::to_string(side) + " operation " + std::to_string(k);
            expect_not_open(p);
            EXPECT_EQ(other_refusals(p), 0) << at;
            const bool seen = f.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported) + f.count(TPP_LINK_EV_LOST, TPP_LINK_LOST_SECURITY) > 0 || f.counters().auth > 0;
            EXPECT_TRUE(seen) << at;
        }
    }
}

}  // namespace
