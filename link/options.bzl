"""The build options of the Link core: their names, and the defines they set (tpp_options declares a bool flag and a config_setting for each).

bazel build --//link:counters=false   leaves the 35 counters (spec.md section 13) out of the state.
bazel build --//link:calls=false      leaves calls (REQUEST, REPLY, CANCEL) out; calls_off.c stands in.
bazel build --//link:stream=false     leaves the stream binding (COBS frame, frame splitter) out.
All three are on by default. What the core does with an option off is in link/include/tpp/link/core/state.h; tests that need an option are marked with needs_features
in link/options.bzl.

The board of the build is a flag of its own, defined in link/platforms/BUILD.bazel:
bazel build --//link/platforms:board=host   picks the OS port and the board of a computer (the default); with any other value only what needs no OS is built.
(CMake: -DTPP_LINK_BOARD=host, see link/CMakeLists.txt.)
"""

load("@bazel_skylib//rules:common_settings.bzl", "bool_flag")

OPTIONS = ["counters", "calls", "stream"]

def tpp_options(name):
    """Declares the flags //link:counters, :calls and :stream (true by default) and the settings :counters_off, :calls_off and :stream_off.

    Args:
        name: Unused; a macro has one by convention. The targets have the fixed names above.
    """
    for option in OPTIONS:
        bool_flag(
            name = option,
            build_setting_default = True,
        )
        native.config_setting(
            name = option + "_off",
            flag_values = {":" + option: "False"},
        )

def tpp_option_defines():
    """The defines TPP_LINK_COUNTERS, TPP_LINK_CALLS and TPP_LINK_STREAM (0 or 1) that follow the flags.

    Returns:
        A list for the defines of a cc_library.
    """
    defines = []
    for option in OPTIONS:
        macro = "TPP_LINK_" + option.upper()
        defines = defines + select({
            ":" + option + "_off": [macro + "=0"],
            "//conditions:default": [macro + "=1"],
        })
    return defines

def needs_features(features):
    """target_compatible_with for a test that cannot pass when a build option of //link is off.

    Bazel then skips the test and says so ("Target ... is incompatible and cannot be built"); it never passes without running.

    Args:
        features: list of the names of the options of //link that the test needs: "calls", "stream".

    Returns:
        A list for target_compatible_with.
    """
    compat = []
    for feature in features:
        compat = compat + select({
            "//link:%s_off" % feature: ["@platforms//:incompatible"],
            "//conditions:default": [],
        })
    return compat
