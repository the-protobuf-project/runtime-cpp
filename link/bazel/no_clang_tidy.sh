#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The clang-tidy of the tidy aspect when no --config=tidy names one (//bazel:clang_tidy): it fails and says what to run.
echo "no clang-tidy: run with --config=tidy (link/bazel/common.bazelrc), which names @llvm_toolchain//:clang-tidy" >&2
exit 1
