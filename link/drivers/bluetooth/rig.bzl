# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The fake stack and the rig of the Bluetooth tests, made for one build of the binding."""

load("//bazel:defs.bzl", "tpp_cc_library")

def tpp_bt_rig(suffix):
    """The fake stack (a port that a test drives as a central would, posting from a task of its own) and the rig that the tests share, for the binding ":bluetooth" + suffix.

    Args:
        suffix: "" (the binding of the host's CPU), "_small" (a unit of 100 at most) or "_locked" (the lock variant of the hand-over queue).
    """
    tpp_cc_library(
        name = "fake" + suffix,
        testonly = True,
        srcs = [
            "test/fake.cc",
            "test/fake_port.cc",
            "test/fake_port_c.cc",
        ],
        hdrs = ["test/fake.h"],
        linkopts = ["-pthread"],
        visibility = ["//visibility:public"],  # testonly: firmware's runner runs over it too (tpp_runtime_cc.firmware, core/tests)
        deps = [":bluetooth" + suffix],
    )
    tpp_cc_library(
        name = "rig" + suffix,
        testonly = True,
        hdrs = [
            "test/app.h",
            "test/duo.h",
            "test/rig.h",
        ],
        visibility = ["//visibility:public"],  # testonly: tpp_runtime_cc.firmware's core/tests run the runner over it
        deps = [
            ":fake" + suffix,
            "//:link",
            "//drivers/conn",
            "//drivers/conn:wake_cases",
            "//platforms:current_board",
            "//platforms:os",
            "//tests/support",
            "//tests/support:api",
            "@googletest//:gtest",
        ],
    )
