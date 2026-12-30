# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The test of a device of the starter against the Kotlin host of runtime-kotlin (run_starter_cross.sh)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load("//link/bazel/external:external.bzl", "external")

def cross_kotlin_test(name, device):
    """Declares a test that runs a device and the Kotlin host (a deploy jar) over UDP on 127.0.0.1.

    The jar is no input of Bazel: the test is tagged "external" (its result is never cached) and "local" (it needs the loopback). The jars are the folder of the flag
    //link/bazel/external:kotlin_jars, and while it is empty the test is skipped; a missing jar, or one built from other sources than those there now, fails the test with the
    build command (run_starter_cross.sh, which sources link/tests/interop/scripts/kotlin_jar.sh). The host replays over a reply stream, so --//link:streaming=false leaves the test out.

    Args:
        name: Target name.
        device: The label of the device program, started as "DEVICE LOCAL_PORT REMOTE_PORT".
    """
    sh_test(
        name = name,
        size = "medium",
        srcs = ["//link/examples/starter:run_starter_cross.sh"],
        args = ["$(rootpath %s)" % device],
        data = [device],
        tags = [
            "external",
            "kotlin_host",
            "local",
        ],
        **external(["kotlin_jars"], target_compatible_with = needs_features(["streaming"])),
    )
