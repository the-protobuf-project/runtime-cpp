# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of protected peers of different languages (the README of this folder, "Protected peers"): the C peer (c), the Go peer (g), the Rust peer (r) and the Kotlin peer (k) with a
pre-shared key, in every pairing and in both roles, as docs/interop.md section 10 asks.

The Go, the Rust and the Kotlin peer are files of other repositories (scripts/run_cross.sh: TPP_INTEROP_GO, TPP_INTEROP_RUST, the jar): with a variable unset the test prints one SKIPPED line
and passes, with a missing or stale binary it fails and names the build command. The C peer needs the host test provider and the core built with
--//link:security=true, so these tests are left out of a build without the option, like those of sec_tests.bzl.
"""

load("@mbedtls//:defs.bzl", "AVAILABLE")
load("//link:options.bzl", "needs_features")
load(":interop.bzl", "cross_test")

# The pairings: the peer of side A and of side B, as in scripts/run_cross.sh (the Kotlin peer, k, takes the options since runtime-kotlin 59a2bb5).
SEC_PAIRS = {
    "cg": ("c", "g"),
    "gc": ("g", "c"),
    "cr": ("c", "r"),
    "rc": ("r", "c"),
    "gr": ("g", "r"),
    "rg": ("r", "g"),
    "ck": ("c", "k"),
    "kc": ("k", "c"),
    "gk": ("g", "k"),
    "kg": ("k", "g"),
    "rk": ("r", "k"),
    "kr": ("k", "r"),
}

# A fixed test key, no secret: it protects nothing outside these tests (the same as scripts/run_sec.sh).
_KEY = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"

# What a peer is started with, for each protection: the options of docs/interop.md section 10.1 ("off" is no option at all).
_PROTECTION = {
    "key": "--key %s --key-id 7" % _KEY,
    "wrong": "--key %s --key-id 7 --wrong-key" % _KEY,
    "off": "",
}

def _sec_cross_test(name, kinds, a, b, options, **kwargs):
    """One run of the orchestrator with peers of two languages, protected as a and b say (scripts/run_cross.sh, TPP_PEER_ARGS_A and TPP_PEER_ARGS_B).

    Args:
        name: Target name.
        kinds: The peer of side A and of side B ("c", "g", "r" or "k").
        a: Protection of peer A: "key" (the test key), "wrong" (the test key with one bit flipped) or "off".
        b: The same for peer B.
        options: The options of the orchestrator, one string.
        **kwargs: Passed to cross_test (size).
    """
    cross_test(
        name = name,
        a = kinds[0],
        b = kinds[1],
        options = options,
        env = {"TPP_PEER_ARGS_A": _PROTECTION[a], "TPP_PEER_ARGS_B": _PROTECTION[b]},
        target_compatible_with = needs_features(["security"]),
        **kwargs,
    )

def sec_cross_tests():
    """Declares the protected runs of every pairing of the C, the Go and the Rust peer: lockstep, the streaming runs, and the runs that must not open."""
    if not AVAILABLE:
        return  # sec_skipped_test (sec_tests.bzl) says why

    for pair, kinds in SEC_PAIRS.items():
        # Units of 64 bytes: the unit floor of a protected link is 41 (spec.md section 4.2).
        _sec_cross_test(name = "lockstep_mild_sec_%s_test" % pair, kinds = kinds, size = "small", a = "key", b = "key", options = "--seeds 3 --messages 2000 --profile mild --restarts 1 --mtu 64")
        _sec_cross_test(name = "lockstep_harsh_sec_%s_test" % pair, kinds = kinds, size = "medium", a = "key", b = "key", options = "--seeds 3 --messages 2000 --profile harsh --restarts 1 --mtu 64")
        _sec_cross_test(name = "stream_scenarios_sec_%s_test" % pair, kinds = kinds, size = "small", a = "key", b = "key", options = "--scenario all --mtu 64")
        _sec_cross_test(name = "stream_mild_sec_%s_test" % pair, kinds = kinds, size = "medium", a = "key", b = "key", options = "--streams --items 2000 --seeds 1 --profile mild --mtu 64")

        # The runs that must not open (scenarios/scenarios_sec.cc): keys that differ, and one side without a key, each side in turn.
        _sec_cross_test(name = "wrong_key_sec_%s_test" % pair, kinds = kinds, size = "small", a = "key", b = "wrong", options = "--scenario sec-wrong-key --mtu 64")
        _sec_cross_test(name = "one_side_off_sec_%s_test" % pair, kinds = kinds, size = "small", a = "key", b = "off", options = "--scenario sec-one-side-off --mtu 64")
        _sec_cross_test(name = "other_side_off_sec_%s_test" % pair, kinds = kinds, size = "small", a = "off", b = "key", options = "--scenario sec-one-side-off --mtu 64")
