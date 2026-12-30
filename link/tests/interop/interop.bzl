# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of the interop orchestrator against two C peers, and against the C and the Kotlin peer."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link/bazel/external:external.bzl", "external")

def interop_test(name, options, expect = "pass", fault = "none", **kwargs):
    """A test that runs the orchestrator with the C peer on both sides (scripts/run_interop.sh).

    Args:
        name: Target name.
        options: The options of the orchestrator, one string.
        expect: "pass" when every check must hold, "fail" when the run must fail the way a failed check does.
        fault: "none", or the fault peer B is started with (dup-delivery, drop-done).
        **kwargs: Passed to sh_test (size, tags).
    """
    sh_test(
        name = name,
        srcs = ["scripts/run_interop.sh"],
        args = [expect, fault, "$(rootpath :interop)", "$(rootpath :peer)"] + options.split(" "),
        data = [
            ":interop",
            ":peer",
        ],
        **kwargs,
    )

# The flag of link/bazel/external that each kind of peer needs; a test with that letter on a side is skipped while the flag is empty.
PEER_FLAGS = {"g": "go_peer", "k": "kotlin_jars", "r": "rust_peer"}

def cross_test(name, a, b, options, mode = "pass", **kwargs):
    """A test that runs the orchestrator with the C peer (c), the Kotlin peer (k), the Go peer (g) or the Rust peer (r) on each side (scripts/run_cross.sh).

    Args:
        name: Target name.
        a: "c", "k", "g" or "r": the peer on side A.
        b: "c", "k", "g" or "r": the peer on side B.
        options: The options of the orchestrator, one string.
        mode: "pass" (every check must hold) or "equal" (the trace must be that of two C peers, byte for byte).
        **kwargs: Passed to sh_test (size, tags).
    """
    tags = kwargs.pop("tags", [])
    if "k" in a + b:
        # The Kotlin peer is a file of the other repository, and no input of Bazel: "external" keeps a result from being cached, so that the test
        # looks at the jar (and whether its stamp is the digest of the sources now, scripts/run_cross.sh) every time.
        tags = tags + ["local", "kotlin_peer", "external"]
    if "g" in a + b:
        # The same for the Go peer, a binary of runtime-go (TPP_INTEROP_GO, scripts/run_cross.sh): never cached, so that the freshness is looked at every time.
        tags = tags + ["local", "go_peer", "external"]
    if "r" in a + b:
        # The same for the Rust peer, a binary of runtime-rs (TPP_INTEROP_RUST, scripts/run_cross.sh).
        tags = tags + ["local", "rust_peer", "external"]
    flags = [flag for letter, flag in PEER_FLAGS.items() if letter in a + b]
    sh_test(
        name = name,
        srcs = ["scripts/run_cross.sh"],
        args = [mode, a, b, "$(rootpath :interop)", "$(rootpath :peer)"] + options.split(" "),
        data = [
            ":interop",
            ":peer",
            "scripts/kotlin_jar.sh",
        ],
        tags = tags,
        **external(flags, **kwargs),
    )

def cross_jar_test(name):
    """The test of scripts/run_cross.sh's check that the Kotlin peer jar was built from the sources there now (the stamp of scripts/kotlin_jar.sh; scripts/run_cross_jar_test.sh): temporary folders only.

    Args:
        name: Target name.
    """
    sh_test(
        name = name,
        size = "small",
        srcs = ["scripts/run_cross_jar_test.sh"],
        args = ["$(rootpath scripts/run_cross.sh)"],
        data = [
            "scripts/kotlin_jar.sh",
            "scripts/run_cross.sh",
        ],
    )

def cross_go_test(name):
    """The test of scripts/run_cross.sh's check that the Go peer binary is not older than its sources (scripts/run_cross_go_test.sh): temporary folders only.

    Args:
        name: Target name.
    """
    sh_test(
        name = name,
        size = "small",
        srcs = ["scripts/run_cross_go_test.sh"],
        args = ["$(rootpath scripts/run_cross.sh)"],
        data = ["scripts/run_cross.sh"],
    )

def cross_rust_test(name):
    """The test of scripts/run_cross.sh's check that the Rust peer binary is not older than its sources (scripts/run_cross_rust_test.sh): temporary folders only.

    Args:
        name: Target name.
    """
    sh_test(
        name = name,
        size = "small",
        srcs = ["scripts/run_cross_rust_test.sh"],
        args = ["$(rootpath scripts/run_cross.sh)"],
        data = ["scripts/run_cross.sh"],
    )
