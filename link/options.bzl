# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The build options of the Link core: their names, and the defines they set (tpp_options declares a bool flag and a config_setting for each).

bazel build --//link:counters=false   leaves the 35 counters (spec.md section 13) out of the state.
bazel build --//link:calls=false      leaves calls (REQUEST, REPLY, CANCEL) out; calls_off.c stands in.
bazel build --//link:stream=false     leaves the stream binding (COBS frame, frame splitter) out.
bazel build --//link:streaming=false  leaves streaming calls (ITEM, END, RITEM, GRANT, RGRANT, spec.md section 7.7) out; it needs calls (with calls=false it is out whatever is asked).
bazel build --//link:security=true    adds Link's own protection (spec.md sections 3.7 and 10; docs/security.md): the Noise handshake, the SEALED packet and the replay window.
bazel build --//link:trace=true      calls config.on_trace at each moment of call tracing (docs/tracing.md; include/tpp/link/trace.h); off, no emission site is compiled (tools/check_trace_off.sh).
The first four are on by default; security and trace are OFF by default, and the core without it is what it was before the option existed. What the core does with an option off is in link/include/tpp/link/core/options.h; tests that need an option are marked with needs_features
in link/options.bzl.

The board of the build is a flag of its own, defined in link/platforms/BUILD.bazel:
bazel build --//link/platforms:board=host   picks the OS port and the board of a computer (the default); with any other value only what needs no OS is built.
(CMake: -DTPP_LINK_BOARD=host, see link/CMakeLists.txt.)
"""

load("@bazel_skylib//rules:common_settings.bzl", "bool_flag")

OPTIONS = ["counters", "calls", "stream", "streaming", "security", "trace"]

# The options that are off unless asked for.
OFF_BY_DEFAULT = ["security", "trace"]

def tpp_options(name):
    """Declares the flags //:counters, :calls, :stream, :streaming (true by default) and :security and :trace (false by default) and the settings :counters_off, :calls_off, :stream_off, :streaming_off, :security_off and :trace_off.

    Args:
        name: Unused; a macro has one by convention. The targets have the fixed names above.
    """
    for option in OPTIONS:
        bool_flag(
            name = option,
            build_setting_default = option not in OFF_BY_DEFAULT,
        )
        native.config_setting(
            name = option + "_off",
            flag_values = {":" + option: "False"},
        )

def tpp_option_defines():
    """The defines TPP_LINK_COUNTERS, TPP_LINK_CALLS, TPP_LINK_STREAM, TPP_LINK_STREAMING, TPP_LINK_SECURITY and TPP_LINK_TRACE (0 or 1) that follow the flags.

    Returns:
        A list for the defines of a cc_library.
    """
    defines = []
    for option in OPTIONS:
        macro = "TPP_LINK_" + option.upper()
        defines = defines + select({
            Label("//:" + option + "_off"): [macro + "=0"],
            "//conditions:default": [macro + "=1"],
        })
    return defines

def needs_features(features):
    """target_compatible_with for a test that cannot pass when a build option of //:link is off.

    Bazel then skips the test and says so ("Target ... is incompatible and cannot be built"); it never passes without running.

    Args:
        features: list of the names of the options of //:link that the test needs: "calls", "stream", "streaming", "security", "trace".

    Returns:
        A list for target_compatible_with.
    """
    compat = []
    for feature in features:
        compat = compat + select({
            Label("//:%s_off" % feature): ["@platforms//:incompatible"],
            "//conditions:default": [],
        })
        if feature == "streaming":  # streaming needs calls: with calls off it is out too
            compat = compat + select({
                Label("//:calls_off"): ["@platforms//:incompatible"],
                "//conditions:default": [],
            })
    return compat
