# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of the interop orchestrator against the Go peer of runtime-go (docs/interop.md): the C peer (c) and the Go peer (g) in both roles.

The Go peer is a binary of the other repository (scripts/run_cross.sh: TPP_INTEROP_GO, TPP_GO_SOURCES), so these tests are tagged external and local, like the Kotlin ones.
The lockstep and real-time runs of one pairing (pair_tests) are also those of the Rust peer (rust_tests.bzl).
The streaming scripts of the pairings cg and gc are in stream_tests.bzl.
"""

load(":interop.bzl", "cross_go_test", "cross_test")

GO_PAIRS = {
    "cg": ("c", "g"),
    "gc": ("g", "c"),
}

def go_tests():
    """Declares the lockstep runs, the long run, the trace equality and the real-time runs of the pairings with the Go peer, and the freshness test."""

    # The check of scripts/run_cross.sh that the Go peer binary is not older than its sources (fresh, stale, a newer file that is no input, missing, skip).
    cross_go_test(name = "run_cross_go_test")
    for pair, kinds in GO_PAIRS.items():
        pair_tests(pair, kinds)

def pair_tests(pair, kinds):
    """Declares the lockstep runs, the long run, the trace equality and the real-time runs of one pairing of the C peer with a Go or a Rust peer.

    Args:
        pair: The letters of the two sides, the end of every name (cg, gc, cr, rc).
        kinds: The peer of side A and of side B, as in run_cross.sh.
    """

    # The runs of the C pairing (lockstep_*_test of BUILD.bazel) with the Go or the Rust peer on one side.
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
        name = "lockstep_mtu24_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        options = "--seeds 3 --messages 2000 --profile harsh --mtu 24 --restarts 1",
    )

    # The long run: 10,000 messages over the harsh bad link, with a restart.
    cross_test(
        name = "lockstep_long_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        options = "--seeds 1 --messages 10000 --profile harsh --restarts 1",
    )

    # What the Go or the Rust peer does on the wire and in its answers is what two C peers do: the traces are equal, byte for byte. Without restarts, and not on
    # the harsh link: the order of the completions of one session loss, and of the CANCELs of calls that expired together, is unspecified (spec.md
    # sections 7.4 and 8.7), so another core and the C core may differ there and still agree on everything the protocol fixes.
    cross_test(
        name = "lockstep_equal_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        mode = "equal",
        options = "--seeds 3 --messages 2000 --profile mild --restarts 0",
    )
    cross_test(
        name = "lockstep_equal_reorder_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        mode = "equal",
        options = "--seeds 2 --messages 2000 --profile reorder-heavy --restarts 0",
    )

    # Real time over 127.0.0.1. The Go and the Rust peer have no bad link of their own (--bad): --profile none, a plain socket.
    cross_test(
        name = "udp_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        options = "--udp --seeds 1 --messages 500 --profile none",
    )
    cross_test(
        name = "udp_restart_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        options = "--udp --seeds 1 --messages 500 --profile none --restarts 1",
    )
    cross_test(
        name = "udp_mtu24_%s_test" % pair,
        size = "medium",
        a = kinds[0],
        b = kinds[1],
        options = "--udp --seeds 1 --messages 500 --profile none --mtu 24",
    )
