// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/neg_failure.h
 * What the tests of the failure of the crypto interface (spec.md section 10.3) look for in a Pair: the final ACKs and the SECURE messages that a side sent, the refusals that are not
 * UNSUPPORTED, and the checks that a session did not open and sent nothing plain.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_SECURITY_NEG_FAILURE_H_
#define TPP_LINK_TESTS_SECURITY_NEG_FAILURE_H_

#include <gtest/gtest.h>

#include "pair.h"

namespace tpp_sec {

/** The final ACK statuses of spec.md section 3.3 that the tests look for. */
constexpr int32_t kTooLarge = 2, kUnknownId = 3, kUnsupported = 4;

/** How many plain ACKs of channel 0 with this status side from sent. */
inline int acks(const Pair &p, int from, int status) {
    int n = 0;
    for (const auto &e : p.log) {
        const Unit &u = e.second;
        n += (e.first == from && u.size() == 3 && ((u[0] >> 4) & 3) == 2 && u[0] != 0x30 && u[1] == status) ? 1 : 0;
    }
    return n;
}

/** How many SECURE messages side from sent. */
inline int secures(const Pair &p, int from) {
    int n = 0;
    for (const auto &e : p.log) {
        n += (e.first == from && is_secure(e.second)) ? 1 : 0;
    }
    return n;
}

/** The refusal events of both sides that are not UNSUPPORTED: a fault of the library is never AUTH (nothing is known to be wrong with the peer). */
inline int other_refusals(const Pair &p) {
    int n = 0;
    for (const Side *s : {&p.a, &p.b}) {
        for (const auto &e : s->events) {
            n += (e.code == TPP_LINK_EV_SECURITY_REFUSED && e.arg != kUnsupported) ? 1 : 0;
        }
    }
    return n;
}

/** The session is not open and no required side sent anything plain that it may not. */
inline void expect_not_open(Pair &p) {
    EXPECT_FALSE(p.open());
    EXPECT_EQ(p.leaks(0), 0);
    EXPECT_EQ(p.leaks(1), 0);
}

}  // namespace tpp_sec

#endif /* TPP_LINK_TESTS_SECURITY_NEG_FAILURE_H_ */
