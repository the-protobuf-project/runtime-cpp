# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The programs and folders that some tests need from outside this repository (a Go or Rust peer, a broker, the Kotlin jars), as build settings.

Each is a string flag of //link/bazel/external that is empty by default: bazelisk test --//link/bazel/external:go_peer=/path/to/linkpeer //... . A test that needs one is
incompatible while the flag is empty, so Bazel reports it as SKIPPED in its summary (the way the tests of the security option are), and it never passes without running.
With the flag set, the test gets the value in the environment variable of the flag (FLAGS), and a missing, stale or broken program FAILS it with the command to run. Local values go
in user.bazelrc as lines like "common --//link/bazel/external:go_peer=/path/to/linkpeer"; link/bazel/external/README.md says which test needs which.
"""

load("@bazel_skylib//rules:common_settings.bzl", "BuildSettingInfo", "string_flag")

# The flags, each with the environment variable of the test that receives its value, and what it is.
FLAGS = {
    "go_peer": ("TPP_INTEROP_GO", "the linkpeer binary of runtime-go (link/cmd/linkpeer)"),
    "kotlin_jars": ("TPP_KOTLIN_JARS", "the folder of the Kotlin jars that link/tests/interop/scripts/build_kotlin_jars.sh writes"),
    "mqtt_broker": ("TPP_MQTT_BROKER", "the MQTT broker program of docs/mqtt.md section 6"),
    "rust_peer": ("TPP_INTEROP_RUST", "the linkpeer binary of runtime-rs (link/src/bin/linkpeer)"),
    "starter_go_host": ("TPP_STARTER_GO_HOST", "the starter_host binary of runtime-go"),
    "starter_rust_host": ("TPP_STARTER_RUST_HOST", "the starter_host example of runtime-rs"),
}

def _variable_impl(ctx):
    return [platform_common.TemplateVariableInfo({ctx.attr.variable: ctx.attr.flag[BuildSettingInfo].value})]

_variable = rule(
    implementation = _variable_impl,
    attrs = {
        "flag": attr.label(providers = [BuildSettingInfo], doc = "The string flag."),
        "variable": attr.string(doc = "The name of the make variable that holds its value."),
    },
    doc = "Makes the value of a string flag a make variable, which the env of a test can use.",
)

def external_flags(name):
    """Declares in link/bazel/external the flags of FLAGS (empty by default), the settings that say a flag is empty, and the make variables that carry the values.

    Args:
        name: Unused; a macro has one by convention. The targets are named by FLAGS, with the suffixes _unset and _variable.
    """
    for flag, (variable, _) in FLAGS.items():
        string_flag(name = flag, build_setting_default = "")
        native.config_setting(name = flag + "_unset", flag_values = {":" + flag: ""})
        _variable(name = flag + "_variable", flag = ":" + flag, variable = variable)

def external_compat(names, base = []):
    """The target_compatible_with of a test that needs the flags: incompatible (so skipped) while one is empty.

    Args:
        names: Names of flags of FLAGS.
        base: The target_compatible_with the test has besides.

    Returns:
        A list (with selects) for target_compatible_with.
    """
    compat = base
    for name in names:
        compat = compat + select({
            "//link/bazel/external:%s_unset" % name: ["@platforms//:incompatible"],
            "//conditions:default": [],
        })
    return compat

def external_toolchains(names):
    """The toolchains of a test that needs the flags, the make variables that carry their values.

    Args:
        names: Names of flags of FLAGS.

    Returns:
        A list of labels for toolchains.
    """
    return ["//link/bazel/external:%s_variable" % name for name in names]

def external_env(names, base = {}):
    """The env of a test that needs the flags: each variable of FLAGS with the value of its flag.

    Args:
        names: Names of flags of FLAGS.
        base: The env the test has besides.

    Returns:
        A dict for env.
    """
    env = dict(base)
    for name in names:
        env[FLAGS[name][0]] = "$(%s)" % FLAGS[name][0]
    return env

def external(names, **kwargs):
    """The three arguments for a macro in a .bzl file (a BUILD file cannot use **kwargs: it passes external_compat, external_toolchains and external_env).

    Use it as sh_test(..., **external(["go_peer"], size = "small")). The target_compatible_with, toolchains and env of kwargs are kept and extended.

    Args:
        names: Names of flags of FLAGS.
        **kwargs: The other arguments of the test.

    Returns:
        kwargs with target_compatible_with, toolchains and env added.
    """
    kwargs["target_compatible_with"] = external_compat(names, kwargs.pop("target_compatible_with", []))
    kwargs["toolchains"] = kwargs.pop("toolchains", []) + external_toolchains(names)
    kwargs["env"] = external_env(names, kwargs.pop("env", {}))
    return kwargs
