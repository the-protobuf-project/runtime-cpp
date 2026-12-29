# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of the CAN binding between peers, over CAN frames in UDP datagrams on 127.0.0.1 (the test-only port link/platforms/stacks/can/udp): the C peer (c) with the C peer and
with the Go peer (g) in both roles, classic and FD frames, and one protected pair of C peers.

The Go peer is a file of the other repository (scripts/run_cross.sh: TPP_INTEROP_GO): with the variable unset a test with a g in it prints one SKIPPED line and passes, with a missing or stale
binary it fails and names the build command. A UDP datagram can be lost under load, which the binding repairs (a unit that is lost is sent again by Link, as on a bus that drops a
frame), so these tests do not ask for a run with no repair; scripts/run_cross.sh asks of every C peer that its counters CAN_BAD_FRAME, CAN_N_AS and CAN_N_AR stayed 0, as the Go tests do.
"""

load("@mbedtls//:defs.bzl", "AVAILABLE")
load("//link:options.bzl", "needs_features")
load(":interop.bzl", "cross_test")

# The pairings: the peer of side A and of side B, as in run_cross.sh.
CAN_PAIRS = {
    "cc": ("c", "c"),
    "cg": ("c", "g"),
    "gc": ("g", "c"),
}

# The frames: classic (8 bytes of data) and CAN FD with the bit rate switch (64 bytes).
CAN_FORMATS = {
    "classic": "",
    "fd": " --fd",
}

# A fixed test key, no secret: it protects nothing outside these tests (the same as sec_cross_tests.bzl).
_KEY = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"

def can_tests():
    """Declares, for every pairing and both frame formats, the scripted run (a session, publishes, a call, a ping, messages and calls of 4,500 bytes) and the soak run of 500 messages."""
    for pair, kinds in CAN_PAIRS.items():
        for fmt, flag in CAN_FORMATS.items():
            cross_test(
                name = "can_script_%s_%s_test" % (fmt, pair),
                size = "small",
                a = kinds[0],
                b = kinds[1],
                options = "--can-script" + flag,
                tags = ["local"],
            )
            cross_test(
                name = "can_soak_%s_%s_test" % (fmt, pair),
                size = "medium",
                a = kinds[0],
                b = kinds[1],
                options = "--can --seeds 2 --messages 500" + flag,
                tags = ["local"],
            )

    if not AVAILABLE:
        return  # sec_skipped_test (sec_tests.bzl) says why

    # One protected pair of C peers (the Go peer takes no key in its CAN mode): the same runs with --key, as sec_cross_tests.bzl.
    for run, options in {"script": "--can-script", "soak": "--can --seeds 1 --messages 500"}.items():
        cross_test(
            name = "can_%s_sec_cc_test" % run,
            size = "small",
            a = "c",
            b = "c",
            options = options,
            env = {"TPP_PEER_ARGS_A": "--key %s --key-id 7" % _KEY, "TPP_PEER_ARGS_B": "--key %s --key-id 7" % _KEY},
            tags = ["local"],
            target_compatible_with = needs_features(["security"]),
        )
