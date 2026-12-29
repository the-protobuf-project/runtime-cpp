# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of protected peers (the README of this folder, "Protected peers"): two C peers with a pre-shared key, in lockstep and in the streaming runs, and the runs that must not open.

They need the host test provider (Mbed TLS folder, TPP_MBEDTLS_DIR in user.bazelrc) and the core built with --//link:security=true. Without the folder one test prints a SKIPPED line; without the option the tests are incompatible.
"""

load("@mbedtls//:defs.bzl", "AVAILABLE")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")

def _sec_test(name, a, b, options, expect = "pass", **kwargs):
    """One run of the orchestrator with the C peers protected as a and b say (scripts/run_sec.sh).

    Args:
        name: Target name.
        a: Protection of peer A: "key" (the test key), "wrong" (the test key with one bit flipped) or "off".
        b: The same for peer B.
        options: The options of the orchestrator, one string.
        expect: "pass", or "fail" when the run must fail the way a failed check does.
        **kwargs: Passed to sh_test (size).
    """
    sh_test(
        name = name,
        srcs = ["scripts/run_sec.sh"],
        args = [expect, a, b, "$(rootpath :interop)", "$(rootpath :peer)"] + options.split(" "),
        data = [":interop", ":peer"],
        target_compatible_with = needs_features(["security"]),
        **kwargs,
    )

def sec_tests():
    """Declares the tests of protected peers, or the one that says why they are missing."""
    if not AVAILABLE:
        sh_test(
            name = "sec_skipped_test",
            srcs = ["scripts/skipped_sec.sh"],
            size = "small",
            target_compatible_with = ["@platforms//:incompatible"],
        )
        return

    # Units of 64 bytes: the unit floor of a protected link is 41 (spec.md section 4.2), and the soak's default sizes 24 and 40 are below it.
    _sec_test(name = "lockstep_mild_sec_test", size = "small", a = "key", b = "key", options = "--seeds 3 --messages 2000 --profile mild --restarts 1 --mtu 64")
    _sec_test(name = "lockstep_harsh_sec_test", size = "medium", a = "key", b = "key", options = "--seeds 3 --messages 2000 --profile harsh --restarts 1 --mtu 64")
    _sec_test(name = "lockstep_reorder_sec_test", size = "medium", a = "key", b = "key", options = "--seeds 2 --messages 1000 --profile reorder-heavy --mtu 128")
    _sec_test(name = "stream_scenarios_sec_test", size = "small", a = "key", b = "key", options = "--scenario all --mtu 64")
    _sec_test(name = "stream_mild_sec_test", size = "medium", a = "key", b = "key", options = "--streams --items 2000 --seeds 1 --profile mild --mtu 64")

    # The runs that must not open: scripted (scenarios/scenarios_sec.cc), and a lockstep run, which must fail.
    _sec_test(name = "wrong_key_sec_test", size = "small", a = "key", b = "wrong", options = "--scenario sec-wrong-key --mtu 64")
    _sec_test(name = "one_side_off_sec_test", size = "small", a = "key", b = "off", options = "--scenario sec-one-side-off --mtu 64")
    _sec_test(name = "other_side_off_sec_test", size = "small", a = "off", b = "key", options = "--scenario sec-one-side-off --mtu 64")
    _sec_test(name = "lockstep_wrong_key_sec_test", size = "small", a = "wrong", b = "key", expect = "fail", options = "--seeds 1 --messages 50 --profile mild --mtu 64")
    _sec_test(name = "lockstep_one_side_off_sec_test", size = "small", a = "key", b = "off", expect = "fail", options = "--seeds 1 --messages 50 --profile mild --mtu 64")
