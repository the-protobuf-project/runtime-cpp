# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The test of a device of the starter against the Rust host of runtime-rs (run_starter_rust_cross.sh)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load("//link/bazel/external:external.bzl", "external")

def cross_rust_test(name, device):
    """Declares a test that runs a device and the Rust host over UDP on 127.0.0.1.

    The host is the example starter_host of runtime-rs, which is no input of Bazel: the test is tagged "external" (its result is never cached) and "local" (it needs the
    loopback), and it takes the binary from the flag below (Bazel passes it as TPP_STARTER_RUST_HOST). The binary is the flag //link/bazel/external:starter_rust_host: while it is empty the test is skipped (incompatible); a missing or old binary fails it with the build command. The host replays readings over a reply stream, so a build with --//link:streaming=false leaves
    the test out.

    Args:
        name: Target name.
        device: The label of the device program, started as "DEVICE LOCAL_PORT REMOTE_PORT".
    """
    sh_test(
        name = name,
        size = "medium",
        srcs = ["//link/examples/starter:run_starter_rust_cross.sh"],
        args = ["$(rootpath %s)" % device],
        data = [
            device,
            "//link/examples/starter:run_starter_cross_common.sh",
        ],
        tags = [
            "external",
            "rust_host",
            "local",
        ],
        **external(["starter_rust_host"], target_compatible_with = needs_features(["streaming"])),
    )
