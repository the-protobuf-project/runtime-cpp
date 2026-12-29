// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/hello_caps_test.cc The capabilities byte of the HELLO of a link in a build with security (spec.md sections 3.4 and 10.2): bit 1 SECURE is 1 on a required side and 0 on an off side, every other
 * reserved bit is 0, and the byte is the same in every HELLO of one side. The packet builder alone (tests/packet/build_test.cc) sends the bit as given; which link gives it is decided here. @ingroup link_tests */
#include <gtest/gtest.h>

#include "pair.h"

using namespace tpp_sec;

namespace {

constexpr uint8_t kReliable = 0x01;  // bit 0: the transport of Pair is reliable and ordered
constexpr uint8_t kSecure = 0x02;    // bit 1

// The byte 15 of every HELLO that side sent; also checks that it is the same in all of them.
uint8_t capabilities_of(const Pair &p, int side) {
    int seen = 0;
    uint8_t value = 0;
    for (const auto &entry : p.log) {
        if (entry.first != side || !is_hello(entry.second)) {
            continue;
        }
        const uint8_t byte = entry.second.at(15);
        EXPECT_TRUE(seen == 0 || byte == value) << "side " << side << " changed its capabilities inside one run";
        value = byte;
        seen++;
    }
    EXPECT_GE(seen, 1) << "side " << side << " sent no HELLO";
    return value;
}

/// Starts both ends of p and lets five seconds pass, time for the HELLOs of the repeat schedule.
void run(Pair &p) {
    p.up();
    p.advance(5000);  // more HELLOs of the repeat schedule when the session did not open
}

TEST(HelloCaps, RequiredSideSendsOnlyTheSecureBitAndReliable) {
    Pair p;
    run(p);
    EXPECT_EQ(capabilities_of(p, 0), kReliable | kSecure);
    EXPECT_EQ(capabilities_of(p, 1), kReliable | kSecure);
}

TEST(HelloCaps, OffSideInABuildWithSecuritySendsTheBitAsZero) {
    Pair p(true, false);
    run(p);
    EXPECT_EQ(capabilities_of(p, 0), kReliable | kSecure);
    EXPECT_EQ(capabilities_of(p, 1), kReliable);
    Pair q(false, true);
    run(q);
    EXPECT_EQ(capabilities_of(q, 0), kReliable);
    EXPECT_EQ(capabilities_of(q, 1), kReliable | kSecure);
}

TEST(HelloCaps, BitsThreeAndTwoAreZeroOnEveryHello) {
    for (bool a : {true, false}) {
        for (bool b : {true, false}) {
            Pair p(a, b);
            run(p);
            EXPECT_EQ(capabilities_of(p, 0) & 0x0C, 0);
            EXPECT_EQ(capabilities_of(p, 1) & 0x0C, 0);
        }
    }
}

}  // namespace
