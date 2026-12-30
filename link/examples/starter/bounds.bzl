# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The case bounds of the starter README, the host in C against a device of this repository (run_starter_bounds.sh)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load(":cross_go.bzl", "cross_go_test")

def bounds_tests(name, device):
    """Declares NAME_test (the device and the host in C, starter_host_test -case bounds) and NAME_go_test (the Go host, -case bounds), over UDP on 127.0.0.1.

    The twelve steps take about 8 s. The host replays readings over a reply stream, so a build with --//link:streaming=false leaves the tests out. The Go test is
    skipped while the flag //link/bazel/external:starter_go_host is empty (cross_go.bzl).

    Args:
        name: Prefix of the target names.
        device: The label of the device program, started as "DEVICE LOCAL_PORT REMOTE_PORT".
    """
    cross_go_test(name = name + "_go_test", device = device, case = "bounds")
    sh_test(
        name = name + "_test",
        size = "medium",
        srcs = ["//link/examples/starter:run_starter_bounds.sh"],
        args = [
            "$(rootpath %s)" % device,
            "$(rootpath //link/examples/starter:starter_host_test)",
        ],
        data = [
            device,
            "//link/examples/starter:run_starter_bounds_check.sh",
            "//link/examples/starter:run_starter_cross_common.sh",
            "//link/examples/starter:starter_host_test",
        ],
        tags = ["local"],
        target_compatible_with = needs_features(["streaming"]),
    )
