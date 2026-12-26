"""The build options of the Link core: their names, and the defines they set (tpp_options declares a bool flag and a config_setting for each).

bazel build --//src/tpp:counters=false   leaves the 35 counters (spec.md section 13) out of the state.
bazel build --//src/tpp:calls=false      leaves calls (REQUEST, REPLY, CANCEL) out; calls_off.c stands in.
bazel build --//src/tpp:stream=false     leaves the stream binding (COBS frame, frame splitter) out.
All three are on by default. What the core does with an option off is in src/tpp/link/core/state.h; tests that need an option are marked with needs_features
in bazel/defs.bzl.
"""

load("@bazel_skylib//rules:common_settings.bzl", "bool_flag")

OPTIONS = ["counters", "calls", "stream"]

def tpp_options(name):
    """Declares the flags //src/tpp:counters, :calls and :stream (true by default) and the settings :counters_off, :calls_off and :stream_off.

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
