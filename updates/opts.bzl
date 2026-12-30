# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The flags of the libraries that include nanopb's pb.h (the generated service and the glue): the repository warnings except -Wpedantic (pb.h includes <limits.h>, whose #include_next the
GNU embedded toolchains call a GCC extension), and the machine flags of the platform, as link/bazel/defs.bzl has them (private there)."""

load("@tpp_runtime_cc.link//bazel:language.bzl", "C_STD", "WARNINGS", "WERROR_OPTS")

OWN_OPTS = ["-std=" + C_STD] + [w for w in WARNINGS if w != "-Wpedantic"] + WERROR_OPTS

MACHINE_OPTS = select({
    "@tpp_runtime_cc.link//bazel/platforms:is_cortex_m4": ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=soft"],
    "@tpp_runtime_cc.link//bazel/platforms:is_cortex_m4f": ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=hard", "-mfpu=fpv4-sp-d16"],
    "@tpp_runtime_cc.link//bazel/platforms:is_cortex_m0plus": ["-mcpu=cortex-m0plus", "-mthumb", "-mfloat-abi=soft"],
    "@tpp_runtime_cc.link//bazel/platforms:is_cortex_m33": ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft"],
    "@tpp_runtime_cc.link//bazel/platforms:is_rv32imc": ["-march=rv32imc", "-mabi=ilp32"],
    "@tpp_runtime_cc.link//bazel/platforms:is_rv32imac": ["-march=rv32imac", "-mabi=ilp32"],
    "//conditions:default": [],
})
