# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The targets of the MQTT 5 codec fuzz target (fuzz/BUILD.bazel): the checks, the libFuzzer target, the standalone driver and its corpus test."""

load("@rules_cc//cc:defs.bzl", "cc_binary", "cc_library", "cc_test")
load("//tools/bazel:defs.bzl", "tpp_fuzz_test")
load("//tools/bazel:language.bzl", "CXX_OPTS")

def mqtt_fuzz():
    """Makes mqtt_checks, mqtt_fuzz (libFuzzer, manual), mqtt_driver and mqtt_driver_test (the corpus and 20000 seeded mutations)."""
    cc_library(
        name = "mqtt_checks",
        testonly = True,
        srcs = ["mqtt/mqtt_check.cc", "mqtt/mqtt_seeds.cc"],
        hdrs = ["mqtt/mqtt_check.h"],
        cxxopts = CXX_OPTS,
        deps = [
            ":checks",
            "//link/platforms/stacks/mqtt/client:codec",
            "//link/platforms/stacks/mqtt/client:peer",
        ],
    )
    tpp_fuzz_test(
        name = "mqtt_fuzz",
        testonly = True,
        srcs = ["mqtt/mqtt_fuzz.cc"],
        corpus = native.glob(["corpus/mqtt/*.bin"]),
        tags = ["fuzz", "manual"],
        deps = [":mqtt_checks"],
    )
    cc_binary(
        name = "mqtt_driver",
        testonly = True,
        srcs = ["mqtt/mqtt_driver.cc", "mqtt/mqtt_fuzz.cc"],
        cxxopts = CXX_OPTS,
        deps = [":mqtt_checks"],
    )
    cc_test(
        name = "mqtt_driver_test",
        size = "small",
        srcs = ["mqtt/mqtt_driver.cc", "mqtt/mqtt_fuzz.cc"],
        args = ["--corpus=link/fuzz/corpus/mqtt", "--seed=1", "--iterations=20000"],
        cxxopts = CXX_OPTS,
        data = native.glob(["corpus/mqtt/*.bin"]),
        deps = [":mqtt_checks"],
    )
