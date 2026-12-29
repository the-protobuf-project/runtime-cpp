// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/neg_failure_test.cc The failure of the crypto interface (spec.md section 10.3, "Failure of the crypto interface"): a fault that is neither a failed tag nor a rejected X25519 value. The side that
 * reads a SECURE message answers it UNSUPPORTED, an initiator that cannot build message 1 does not start, a failed seal loses the session (cause SECURITY), a failed open is
 * dropped as AUTH, and nothing is ever sent plain. These are tests of the code; they do not show that the design is secure. @ingroup link_tests */
#include "neg_failure.h"

using namespace tpp_sec;

namespace {

TEST(NegFailure, TheResponderAnswersMessage1UnsupportedAndBuildsNoMessage2) {
    for (int fault = 0; fault < 3; fault++) {
        Pair p;  // A is the responder
        if (fault == 0) {
            p.a.crypto.dh_rc = TPP_LINK_CRYPTO_E_FAIL;
        } else if (fault == 1) {
            p.a.crypto.clear_keys();
        } else {
            p.a.crypto.open_rc = TPP_LINK_CRYPTO_E_FAIL;  // the tag of message 1 cannot be checked: not a failed tag
        }
        p.up();
        expect_not_open(p);
        EXPECT_EQ(acks(p, 0, kUnsupported), 1) << fault;
        EXPECT_EQ(secures(p, 0), 0) << fault;
        EXPECT_EQ(p.a.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported), 1) << fault;
        EXPECT_EQ(p.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported), 1) << fault;
        EXPECT_EQ(other_refusals(p), 0) << fault;
        EXPECT_EQ(p.a.counters().auth + p.b.counters().auth, 0u) << fault;
    }
}

TEST(NegFailure, TheInitiatorAnswersMessage2Unsupported) {
    for (int fault = 0; fault < 2; fault++) {
        Pair p;  // B is the initiator
        (fault == 0 ? p.b.crypto.dh_rc : p.b.crypto.open_rc) = TPP_LINK_CRYPTO_E_FAIL;
        p.up();
        expect_not_open(p);
        EXPECT_EQ(secures(p, 0), 1) << fault;
        EXPECT_EQ(acks(p, 1, kUnsupported), 1) << fault;
        EXPECT_EQ(p.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported), 1) << fault;
        EXPECT_EQ(p.a.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported), 1) << fault;
        EXPECT_EQ(other_refusals(p), 0) << fault;
    }
}

TEST(NegFailure, AnInitiatorThatCannotBuildMessage1DoesNotStart) {
    Pair p;
    p.b.crypto.clear_keys();
    p.up();
    expect_not_open(p);
    EXPECT_EQ(p.b.crypto.asked, 1u);
    EXPECT_EQ(secures(p, 0) + secures(p, 1), 0);
    EXPECT_EQ(p.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported), 1);
    EXPECT_EQ(p.a.count(TPP_LINK_EV_SECURITY_REFUSED), 0);
    EXPECT_TRUE(tpp_link_get_state(p.b.link) == TPP_LINK_STATE_ESTABLISHED);
}

TEST(NegFailure, TheUnitFloorAndTheOwnKeyComeBeforeTheKeyPair) {
    Pair noKey;  // the key pair is not asked for, so the status stays UNKNOWN_ID
    noKey.b.has_key = false;
    noKey.b.crypto.clear_keys();
    noKey.up();
    EXPECT_EQ(noKey.b.crypto.asked, 0u);
    EXPECT_EQ(noKey.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnknownId), 1);
    EXPECT_EQ(noKey.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnsupported), 0);
    Pair low(true, true, 244, 40);  // both fail: the unit floor is the one reported
    low.b.has_key = false;
    low.b.crypto.clear_keys();
    low.up();
    EXPECT_EQ(low.b.crypto.asked, 0u);
    EXPECT_EQ(low.b.count(TPP_LINK_EV_SECURITY_REFUSED, kTooLarge), 1);
    EXPECT_EQ(low.b.count(TPP_LINK_EV_SECURITY_REFUSED, kUnknownId), 0);
}

TEST(NegFailure, ASideThatDidNotStartAnswersASecureMessageWithItsStatus) {
    Pair ref;  // the message 2 that the responder would have sent: the same nonces and keys give the same bytes
    ref.up();
    Unit m2;
    for (const auto &e : ref.log) {
        if (e.first == 0 && is_secure(e.second) && m2.empty()) {
            m2 = e.second;
        }
    }
    ASSERT_FALSE(m2.empty());
    for (int which = 0; which < 2; which++) {
        Pair p;
        p.b.crypto.clear_keys();
        p.b.has_key = which == 0;  // 0: the key pair fails (UNSUPPORTED); 1: no key (UNKNOWN_ID, the key pair is not asked for)
        p.up();
        ASSERT_EQ(secures(p, 1), 0);
        (void)tpp_link_receive(p.b.link, m2.data(), static_cast<uint32_t>(m2.size()), p.now);
        p.pump();
        EXPECT_EQ(acks(p, 1, which == 0 ? kUnsupported : kUnknownId), 1) << which;
        EXPECT_EQ(p.b.count(TPP_LINK_EV_SECURITY_REFUSED), 1) << which;
    }
}

}  // namespace
