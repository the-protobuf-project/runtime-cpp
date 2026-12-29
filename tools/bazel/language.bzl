# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Language standards and warning flags: the one place to change them.

CMakeLists.txt reads C_STD and CXX_STD from this file, so edit only the two
quoted values below.
"""

C_STD = "c11"
CXX_STD = "c++20"

WARNINGS = [
    "-Wall",
    "-Wextra",
    "-Wpedantic",
    "-Wconversion",
    "-Wshadow",
]

# -Werror is not part of WARNINGS: a newer compiler in a user's project must not
# break their build. It is added only when //tools/bazel:werror is true, which the
# .bazelrc of this repository turns on.
WERROR_OPTS = select({
    Label("//tools/bazel:werror_enabled"): ["-Werror"],
    "//conditions:default": [],
})

C_OPTS = ["-std=" + C_STD] + WARNINGS + WERROR_OPTS

# A designated initializer that leaves out optional fields is how the options of this repository are written. Newer versions of
# clang warn about it in -Wextra; GCC and every clang know this name for the group.
CXX_OPTS = ["-std=" + CXX_STD, "-fno-exceptions", "-fno-rtti"] + WARNINGS + ["-Wno-missing-field-initializers"] + WERROR_OPTS
