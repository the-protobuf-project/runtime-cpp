# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Target macros that apply the repository language flags in one place."""

load("@rules_fuzzing//fuzzing:cc_defs.bzl", "cc_fuzz_test")
load(":cc.bzl", "cc_library", "cc_test")
load(":language.bzl", "CXX_OPTS", "C_OPTS")

# Machine flags chosen by the target platform; empty on the host.
_MACHINE_OPTS = select({
    Label("//link/bazel/platforms:is_cortex_m4"): ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=soft"],
    Label("//link/bazel/platforms:is_cortex_m4f"): [
        "-mcpu=cortex-m4",
        "-mthumb",
        "-mfloat-abi=hard",
        "-mfpu=fpv4-sp-d16",
    ],
    Label("//link/bazel/platforms:is_cortex_m0plus"): ["-mcpu=cortex-m0plus", "-mthumb", "-mfloat-abi=soft"],
    Label("//link/bazel/platforms:is_cortex_m33"): ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft"],
    Label("//link/bazel/platforms:is_rv32imc"): ["-march=rv32imc", "-mabi=ilp32"],
    Label("//link/bazel/platforms:is_rv32imac"): ["-march=rv32imac", "-mabi=ilp32"],
    "//conditions:default": [],
})

def tpp_c_library(name, **kwargs):
    """A C library built with the repository C flags, with no allocation.

    Args:
        name: Target name.
        **kwargs: Passed to cc_library (srcs, hdrs, deps, visibility).
    """
    cc_library(
        name = name,
        conlyopts = C_OPTS,
        copts = _MACHINE_OPTS,
        **kwargs,
    )

def tpp_cc_library(name, **kwargs):
    """A header-only C++ library built without exceptions or RTTI.

    Args:
        name: Target name.
        **kwargs: Passed to cc_library (hdrs, deps, visibility).
    """
    cc_library(
        name = name,
        cxxopts = CXX_OPTS,
        copts = _MACHINE_OPTS,
        **kwargs,
    )

def tpp_cc_test(name, **kwargs):
    """A googletest test built with the repository C++ flags.

    Args:
        name: Target name.
        **kwargs: Passed to cc_test (srcs, deps, data, args).
    """
    deps = kwargs.pop("deps", []) + ["@googletest//:gtest_main"]
    cc_test(
        name = name,
        cxxopts = CXX_OPTS,
        deps = deps,
        **kwargs,
    )

def tpp_fuzz_test(name, **kwargs):
    """A fuzz target; it replays its corpus unless built with --config=fuzz.

    Args:
        name: Target name.
        **kwargs: Passed to cc_fuzz_test (srcs, deps, corpus).
    """
    cc_fuzz_test(
        name = name,
        copts = CXX_OPTS,
        **kwargs,
    )
