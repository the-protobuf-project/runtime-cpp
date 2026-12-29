// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/neg_handshake_test.cc The handshake of the core when something is wrong (spec.md sections 10.3, 10.6 and 10.2): a wrong key, an altered HELLO, a clear SECURE bit, a missing SECURE message, an all-zero
 * X25519 result, a failing library, a missing key, the unit floor and a required side against an off side. In every case the session does not open, and a required side
 * sends nothing plain but HELLOs and the handshake. These are tests of the code; they do not show that the design is secure. @ingroup link_tests */
#include <gtest/gtest.h>

#include "pair.h"

using namespace tpp_sec;

namespace {

constexpr int32_t kTooLarge = 2;   // the ACK statuses of spec.md section 3.3
constexpr int32_t kUnknownId = 3;

// Runs the handshake and two setup timeouts of the clock.
void run(Pair &p) {
    p.up();
    for (int i = 0; i < 4; i++) {
        p.advance(5000);
    }
}

/// Neither end of p is open.
void expect_closed(Pair &p) {
    EXPECT_FALSE(p.open());
    EXPECT_TRUE(tpp_link_get_state(p.a.link) != TPP_LINK_STATE_OPEN);
    EXPECT_TRUE(tpp_link_get_state(p.b.link) != TPP_LINK_STATE_OPEN);
    EXPECT_EQ(p.leaks(0), 0);
    EXPECT_EQ(p.leaks(1), 0);
    EXPECT_NE(p.a.publish({1}, 1, p.now), TPP_LINK_OK);
    EXPECT_NE(p.b.publish({1}, 1, p.now), TPP_LINK_OK);
}

TEST(NegHandshake, ControlBothSidesOpen) {
    Pair p;
    p.up();
    EXPECT_TRUE(p.open());
    EXPECT_EQ(p.leaks(0) + p.leaks(1), 0);
    EXPECT_EQ(p.a.count(TPP_LINK_EV_SECURITY_REFUSED) + p.b.count(TPP_LINK_EV_SECURITY_REFUSED), 0);
    EXPECT_EQ(p.a.count(TPP_LINK_EV_SECURITY_DIFFERS) + p.b.count(TPP_LINK_EV_SECURITY_DIFFERS), 0);
}

TEST(NegHandshake, WrongKeyNeverOpensAndIsCountedAsAuth) {
    Pair p;
    p.b.key[0] ^= 1;
    run(p);
    expect_closed(p);
    EXPECT_GE(p.a.counters().auth, 1u);
    EXPECT_GE(p.a.count(TPP_LINK_EV_SECURITY_REFUSED, TPP_LINK_STATUS_AUTH), 1);
    EXPECT_GE(p.b.count(TPP_LINK_EV_SECURITY_REFUSED, TPP_LINK_STATUS_AUTH), 1);
}

TEST(NegHandshake, AnyChangedHelloByteOfEitherSideNeverOpens) {
    for (int from = 0; from < 2; from++) {
        for (size_t i : {1u, 10u, 11u, 12u, 13u, 14u, 15u, 16u, 17u}) {  // versions, max_packet, max_message, frag_window, capabilities, names_count
            Pair p;
            p.hook = [&](int f, Unit &u) {
                if (f == from && is_hello(u) && u.size() > i) {
                    u[i] ^= (i == 1u ? 0x01 : 0x04);  // the versions byte 11 becomes 10, which is still a version the core speaks: a bound field
                }
                return true;
            };
            run(p);
            EXPECT_FALSE(p.open()) << "side " << from << " byte " << i;
            EXPECT_EQ(p.leaks(0) + p.leaks(1), 0) << "side " << from << " byte " << i;
        }
    }
}

TEST(NegHandshake, AnyChangedByteOfASecureMessageNeverOpens) {
    Pair clean;
    clean.up();
    ASSERT_TRUE(clean.open());
    for (int from = 1; from >= 0; from--) {  // message 1 is B's, message 2 is A's
        size_t len = 0;
        for (const auto &e : clean.log) {
            if (len == 0 && e.first == from && is_secure(e.second)) {
                len = e.second.size();
            }
        }
        ASSERT_GT(len, 0u);
        for (size_t i = 0; i < len; i++) {
            Pair p;
            p.hook = [&](int f, Unit &u) {
                if (f == from && is_secure(u) && u.size() == len) {
                    u[i] ^= 0x01;
                }
                return true;
            };
            run(p);
            EXPECT_FALSE(p.open()) << "message of side " << from << " byte " << i;
            EXPECT_EQ(p.leaks(0) + p.leaks(1), 0) << "message of side " << from << " byte " << i;
        }
    }
}

TEST(NegHandshake, ClearedSecureBitCannotMakeAPlainSession) {
    Pair p;
    p.hook = [](int f, Unit &u) {
        if (f == 1 && is_hello(u) && u.size() > 15) {
            u[15] = static_cast<uint8_t>(u[15] & ~2u);  // the downgrade of spec.md section 10.6
        }
        return true;
    };
    run(p);
    expect_closed(p);
    EXPECT_GE(p.a.count(TPP_LINK_EV_SECURITY_DIFFERS), 1);
}

TEST(NegHandshake, RemovedSecureMessagesEndBySetupTimeout) {
    for (int from = 0; from < 2; from++) {
        Pair p;
        p.hook = [&](int f, Unit &u) { return !(f == from && is_secure(u)); };
        run(p);
        expect_closed(p);
        EXPECT_GE(p.a.count(TPP_LINK_EV_LOST) + p.b.count(TPP_LINK_EV_LOST), 1);
        for (const auto &e : p.log) {
            EXPECT_FALSE(is_sealed(e.second));
        }
    }
}

TEST(NegHandshake, AnAllZeroX25519ResultIsRefusedAtEitherSide) {
    for (int zero_side = 0; zero_side < 2; zero_side++) {
        Pair p;
        (zero_side == 0 ? p.a : p.b).crypto.dh_zero = true;
        run(p);
        expect_closed(p);
        EXPECT_GE(p.a.count(TPP_LINK_EV_SECURITY_REFUSED) + p.b.count(TPP_LINK_EV_SECURITY_REFUSED), 1) << zero_side;
    }
    Pair both;  // both libraries give zero: the two sides would agree on the same keys if the core did not look at the result itself
    both.a.crypto.dh_zero = both.b.crypto.dh_zero = true;
    run(both);
    expect_closed(both);
    EXPECT_GE(both.a.count(TPP_LINK_EV_SECURITY_REFUSED), 1);
    EXPECT_GE(both.b.count(TPP_LINK_EV_SECURITY_REFUSED), 1);
}

TEST(NegHandshake, ARejectedOrFailingLibraryNeverGivesAPlainSession) {
    for (int32_t rc : {TPP_LINK_CRYPTO_E_REJECTED, TPP_LINK_CRYPTO_E_FAIL}) {
        for (int side = 0; side < 2; side++) {
            Pair p;
            (side == 0 ? p.a : p.b).crypto.dh_rc = rc;
            run(p);
            expect_closed(p);
        }
    }
    Pair q;  // a library that has no random source: the ephemeral key cannot be made
    q.b.crypto.clear_keys();
    run(q);
    expect_closed(q);
}

TEST(NegHandshake, NoKeyForTheKeyIdIsRefusedUnknownId) {
    Pair p;
    p.a.has_key = false;
    run(p);
    expect_closed(p);
    EXPECT_GE(p.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnknownId), 1);
}

TEST(NegHandshake, TheUnitFloorIs41) {
    Pair low(true, true, 40);
    run(low);
    expect_closed(low);
    EXPECT_GE(low.a.count(TPP_LINK_EV_SECURITY_REFUSED, kTooLarge), 1);
    for (const auto &e : low.log) {
        EXPECT_FALSE(e.first == 0 && is_secure(e.second));  // the side below the floor sends no SECURE message
    }
    Pair edge(true, true, 41);
    edge.up();
    EXPECT_TRUE(edge.open());
}

TEST(NegHandshake, RequiredAgainstOffNeverOpens) {
    for (int required = 0; required < 2; required++) {
        Pair p(required == 0, required == 1);
        run(p);
        EXPECT_FALSE(p.open());
        Pair &q = p;
        Side &req = required == 0 ? q.a : q.b;
        Side &off = required == 0 ? q.b : q.a;
        EXPECT_GE(req.count(TPP_LINK_EV_SECURITY_DIFFERS), 1);
        EXPECT_EQ(off.count(TPP_LINK_EV_SECURITY_DIFFERS) + off.count(TPP_LINK_EV_SECURITY_REFUSED), 0);
        EXPECT_EQ(q.leaks(required), 0);
        EXPECT_EQ(req.messages.size(), 0u);
    }
}

}  // namespace
