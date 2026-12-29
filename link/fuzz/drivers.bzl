# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The host form of a fuzz target: the standalone driver (library, binary) and its test."""

load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_library", "cc_test")
load("//link:options.bzl", "needs_features")
load("//tools/bazel:language.bzl", "CXX_OPTS")

# The driver finds the sanitizer's death callback with dlsym; glibc before 2.34 keeps dlsym in libdl.
_DL = select({
    "@platforms//os:linux": ["-ldl"],
    "//conditions:default": [],
})

def fuzz_driver(name, fuzz_src, deps, define = None, iterations = 20000, needs = []):
    """Makes NAME_driver_lib, NAME_driver and NAME_driver_test around the entry point in fuzz_src.

    Run one with: bazelisk run --config=asan //link/fuzz:NAME_driver -- --seconds=60 --seed=1.
    The test runs a fixed seed and iteration count, so that a regression shows in //... and in the sanitizer runs.

    Args:
        name: Target stem (packet, stream, reassembly).
        fuzz_src: The file with LLVMFuzzerTestOneInput.
        deps: Libraries of the target (the inputs and the checks).
        define: Preprocessor definition that selects the target in common/driver.cc, or None for the packet target.
        iterations: Iterations of the test.
        needs: Build options of //link that the test needs (needs_features); with one off the test is skipped.
    """
    cc_library(
        name = name + "_driver_lib",
        testonly = True,
        srcs = ["common/driver.cc", fuzz_src],
        cxxopts = CXX_OPTS,
        linkopts = _DL,
        local_defines = [define] if define else [],
        deps = deps,
        alwayslink = True,
    )
    cc_binary(
        name = name + "_driver",
        testonly = True,
        deps = [":" + name + "_driver_lib"],
    )
    cc_test(
        name = name + "_driver_test",
        size = "small",
        args = ["--seed=1", "--iterations=%d" % iterations],
        target_compatible_with = needs_features(needs),
        deps = [":" + name + "_driver_lib"],
    )
