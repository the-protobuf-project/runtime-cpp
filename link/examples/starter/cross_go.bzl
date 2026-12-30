# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The test of a device of the starter against the Go host of runtime-go (run_starter_go_cross.sh)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load("//link/bazel/external:external.bzl", "external")

def cross_go_test(name, device, case = ""):
    """Declares a test that runs a device and the Go host over UDP on 127.0.0.1.

    The host is the binary starter_host of runtime-go, which is no input of Bazel: the test is tagged "external" (its result is never cached) and "local" (it needs the
    loopback), and it takes the binary from the flag below (Bazel passes it as TPP_STARTER_GO_HOST). The binary is the flag //link/bazel/external:starter_go_host: while it is empty the test is skipped (incompatible); a missing or old binary fails it with the build command. The host replays readings over a reply stream, so a build with --//link:streaming=false leaves
    the test out.

    Args:
        name: Target name.
        device: The label of the device program, started as "DEVICE LOCAL_PORT REMOTE_PORT".
        case: "" for the eight phases, or "bounds" for the case of the starter README (the host is started with -case bounds).
    """
    sh_test(
        name = name,
        size = "medium",
        srcs = ["//link/examples/starter:run_starter_go_cross.sh"],
        args = ["$(rootpath %s)" % device] + ([case] if case else []),
        data = [
            device,
            "//link/examples/starter:run_starter_bounds_check.sh",
            "//link/examples/starter:run_starter_cross_common.sh",
        ],
        tags = [
            "external",
            "go_host",
            "local",
        ],
        **external(["starter_go_host"], target_compatible_with = needs_features(["streaming"])),
    )
