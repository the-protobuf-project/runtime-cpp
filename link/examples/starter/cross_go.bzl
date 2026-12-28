"""The test of a device of the starter against the Go host of runtime-go (run_starter_go_cross.sh)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")

def cross_go_test(name, device):
    """Declares a test that runs a device and the Go host over UDP on 127.0.0.1.

    The host is the binary starter_host of runtime-go, which is no input of Bazel: the test is tagged "external" (its result is never cached) and "local" (it needs the
    loopback), and it takes the binary from TPP_STARTER_GO_HOST (`--test_env=TPP_STARTER_GO_HOST=PATH`). With the variable unset it prints SKIPPED and passes, counting for
    nothing; a missing or old binary fails it with the go build command. The host replays readings over a reply stream, so a build with --//link:streaming=false leaves
    the test out.

    Args:
        name: Target name.
        device: The label of the device program, started as "DEVICE LOCAL_PORT REMOTE_PORT".
    """
    sh_test(
        name = name,
        size = "medium",
        srcs = ["//link/examples/starter:run_starter_go_cross.sh"],
        args = ["$(rootpath %s)" % device],
        data = [
            device,
            "//link/examples/starter:run_starter_cross_common.sh",
        ],
        tags = [
            "external",
            "go_host",
            "local",
        ],
        target_compatible_with = needs_features(["streaming"]),
    )
