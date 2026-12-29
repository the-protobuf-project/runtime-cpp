# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of the interop orchestrator against the Rust peer of runtime-rs (docs/interop.md): the C peer (c) and the Rust peer (r) in both roles, and
the Go peer (g) with the Rust peer.

The Rust peer is a binary of the other repository (scripts/run_cross.sh: TPP_INTEROP_RUST, TPP_RUST_SOURCES), so these tests are tagged external and local, like the Go ones.
The streaming scripts of the pairings cr, rc, gr and rg are in stream_tests.bzl. A test with the Go peer needs TPP_INTEROP_GO too.
"""

load(":go_tests.bzl", "pair_tests")
load(":interop.bzl", "cross_rust_test", "cross_test")

RUST_PAIRS = {
    "cr": ("c", "r"),
    "rc": ("r", "c"),
}

# The Go peer with the Rust peer: no C peer on the wire, so no run of the trace equality (that is the C peer's trace) and no real time.
GO_RUST_PAIRS = {
    "gr": ("g", "r"),
    "rg": ("r", "g"),
}

def rust_tests():
    """Declares the lockstep runs, the long run, the trace equality and the real-time runs of the pairings with the Rust peer, and the freshness test."""

    # The check of scripts/run_cross.sh that the Rust peer binary is not older than its sources (fresh, stale, a newer file that is no input, missing, skip).
    cross_rust_test(name = "run_cross_rust_test")
    for pair, kinds in RUST_PAIRS.items():
        pair_tests(pair, kinds)
    for pair, kinds in GO_RUST_PAIRS.items():
        cross_test(
            name = "lockstep_mild_%s_test" % pair,
            size = "small",
            a = kinds[0],
            b = kinds[1],
            options = "--seeds 3 --messages 2000 --profile mild --restarts 1",
        )
        cross_test(
            name = "lockstep_harsh_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--seeds 3 --messages 2000 --profile harsh --restarts 1",
        )
        cross_test(
            name = "lockstep_long_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--seeds 1 --messages 10000 --profile harsh --restarts 1",
        )
