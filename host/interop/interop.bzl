"""The tests of the interop orchestrator against two C peers."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")

def interop_test(name, options, expect = "pass", fault = "none", **kwargs):
    """A test that runs the orchestrator with the C peer on both sides (run_interop.sh).

    Args:
        name: Target name.
        options: The options of the orchestrator, one string.
        expect: "pass" when every check must hold, "fail" when the run must fail the way a failed check does.
        fault: "none", or the fault peer B is started with (dup-delivery, drop-done).
        **kwargs: Passed to sh_test (size, tags).
    """
    sh_test(
        name = name,
        srcs = ["run_interop.sh"],
        args = [expect, fault, "$(rootpath :interop)", "$(rootpath :peer)"] + options.split(" "),
        data = [
            ":interop",
            ":peer",
        ],
        **kwargs,
    )
