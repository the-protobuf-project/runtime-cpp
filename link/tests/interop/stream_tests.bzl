# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The streaming tests of the interop orchestrator (docs/interop.md section 8.5): the C peer (c), the Kotlin peer (k), the Go peer (g) and the Rust peer (r)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load(":interop.bzl", "cross_test", "interop_test")

PAIRS = {
    "cc": ("c", "c"),
    "ck": ("c", "k"),
    "kc": ("k", "c"),
    "kk": ("k", "k"),
    "cg": ("c", "g"),
    "gc": ("g", "c"),
    "cr": ("c", "r"),
    "rc": ("r", "c"),
    "gr": ("g", "r"),
    "rg": ("r", "g"),
}

def _cross(**kwargs):
    """A cross_test that is left out of a build without streaming (needs_features): the peers cannot be given a window then."""
    cross_test(target_compatible_with = needs_features(["streaming"]), **kwargs)

def _interop(**kwargs):
    """An interop_test that is left out of a build without streaming (needs_features)."""
    interop_test(target_compatible_with = needs_features(["streaming"]), **kwargs)

def stream_tests():
    """Declares the fault test, the scripted scenarios, the long runs and the trace equality of the streaming runs.

    The scripted scenarios and the long runs over the bad link (at least 10,000 items in each direction per seed: mild with window 4, reorder-heavy with
    windows 1 and 15, harsh with windows 15 and 2 and short calls, because a harsh link loses the session of a long call) run for every pairing of the C peer
    (c) and the Kotlin peer (k), and the pairings of the C peer with the Go peer (g) or the Rust peer (r) in both roles, and of the Go peer with the Rust peer. The pairings with a k, a g or an r need that peer (scripts/run_cross.sh). The equality tests run the same runs with a Kotlin or a Go peer on one
    side or both and require the trace of two C peers, byte for byte (every unit, every event line, every result code).
    """

    # The streaming commands of the peer (docs/interop.md section 8); a peer built without streaming cannot be given a window.
    sh_test(
        name = "peer_stream_grammar_test",
        size = "small",
        srcs = ["scripts/peer_stream_grammar.sh"],
        args = ["$(rootpath :peer)"],
        data = [":peer"],
        target_compatible_with = needs_features(["streaming"]),
    )

    # A peer that reports a delivery twice must fail the streaming run too (the items are checked where they arrive).
    _interop(
        name = "stream_fault_dup_delivery_test",
        size = "small",
        expect = "fail",
        fault = "dup-delivery",
        options = "--streams --items 500 --seeds 1 --profile mild",
    )
    for pair, kinds in PAIRS.items():
        _cross(
            name = "stream_scenarios_%s_test" % pair,
            size = "small",
            a = kinds[0],
            b = kinds[1],
            options = "--scenario all",
        )
        _cross(
            name = "stream_mild_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--streams --seeds 2 --profile mild --stream-window 4",
        )
        _cross(
            name = "stream_reorder_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--streams --seeds 2 --profile reorder-heavy --stream-window 1,15",
        )
        _cross(
            name = "stream_harsh_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--streams --seeds 2 --profile harsh --stream-window 15,2 --call-items 60",
        )

        if pair != "cc":
            _cross(
                name = "stream_equal_scenarios_%s_test" % pair,
                size = "small",
                a = kinds[0],
                b = kinds[1],
                mode = "equal",
                options = "--scenario all",
            )
            _cross(
                name = "stream_equal_mild_%s_test" % pair,
                size = "medium",
                a = kinds[0],
                b = kinds[1],
                mode = "equal",
                options = "--streams --items 3000 --seeds 2 --profile mild",
            )
            _cross(
                name = "stream_equal_harsh_%s_test" % pair,
                size = "medium",
                a = kinds[0],
                b = kinds[1],
                mode = "equal",
                options = "--streams --items 2000 --seeds 2 --profile harsh --call-items 80",
            )
