"""Target macros that apply the repository language flags in one place."""

load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")
load("@rules_fuzzing//fuzzing:cc_defs.bzl", "cc_fuzz_test")
load(":language.bzl", "CXX_OPTS", "C_OPTS")

# Machine flags chosen by the target platform; empty on the host.
_MACHINE_OPTS = select({
    "//platforms:is_cortex_m4": ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=soft"],
    "//platforms:is_cortex_m4f": [
        "-mcpu=cortex-m4",
        "-mthumb",
        "-mfloat-abi=hard",
        "-mfpu=fpv4-sp-d16",
    ],
    "//platforms:is_rv32imc": ["-march=rv32imc", "-mabi=ilp32"],
    "//conditions:default": [],
})

def needs_features(features):
    """target_compatible_with for a test that cannot pass when a build option of //src/tpp is off.

    Bazel then skips the test and says so ("Target ... is incompatible and cannot be built"); it never passes without running.

    Args:
        features: list of the names of the options of //src/tpp that the test needs: "calls", "stream".

    Returns:
        A list for target_compatible_with.
    """
    compat = []
    for feature in features:
        compat = compat + select({
            "//src/tpp:%s_off" % feature: ["@platforms//:incompatible"],
            "//conditions:default": [],
        })
    return compat

def tpp_c_library(name, **kwargs):
    """A C library built with the repository C flags, with no allocation.

    Args:
        name: Target name.
        **kwargs: Passed to cc_library (srcs, hdrs, deps, visibility).
    """
    cc_library(
        name = name,
        conlyopts = C_OPTS,
        copts = _MACHINE_OPTS,
        **kwargs,
    )

def tpp_cc_library(name, **kwargs):
    """A header-only C++ library built without exceptions or RTTI.

    Args:
        name: Target name.
        **kwargs: Passed to cc_library (hdrs, deps, visibility).
    """
    cc_library(
        name = name,
        cxxopts = CXX_OPTS,
        copts = _MACHINE_OPTS,
        **kwargs,
    )

def tpp_cc_test(name, **kwargs):
    """A googletest test built with the repository C++ flags.

    Args:
        name: Target name.
        **kwargs: Passed to cc_test (srcs, deps, data, args).
    """
    deps = kwargs.pop("deps", []) + ["@googletest//:gtest_main"]
    cc_test(
        name = name,
        cxxopts = CXX_OPTS,
        deps = deps,
        **kwargs,
    )

def tpp_fuzz_test(name, **kwargs):
    """A fuzz target; it replays its corpus unless built with --config=fuzz.

    Args:
        name: Target name.
        **kwargs: Passed to cc_fuzz_test (srcs, deps, corpus).
    """
    cc_fuzz_test(
        name = name,
        copts = CXX_OPTS,
        **kwargs,
    )
