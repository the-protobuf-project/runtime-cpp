# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The fake stack and the rig of the Bluetooth tests, made for one build of the binding."""

load("//tools/bazel:defs.bzl", "tpp_cc_library")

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
        ],
        hdrs = ["test/fake.h"],
        linkopts = ["-pthread"],
        visibility = ["//firmware:member", "//link:member"],  # firmware's runner runs over it too (firmware/core/tests)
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
        visibility = ["//firmware:member", "//link:member"],  # firmware/core/tests runs the runner over it
        deps = [
            ":fake" + suffix,
            "//link",
            "//link/drivers/conn",
            "//link/drivers/conn:wake_cases",
            "//link/platforms:current_board",
            "//link/platforms:os",
            "//link/tests/support",
            "//link/tests/support:api",
            "@googletest//:gtest",
        ],
    )
