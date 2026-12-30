#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Builds the three Bazel modules as a project that depends on them would get them: a new workspace in a temporary folder, a bazel_dep on
# tpp_runtime_cc.link, .updates and .firmware (a local_path_override to this checkout, as the registry's archive would be), and none of their dev
# dependencies. It builds every target of .bcr/*/presubmit.yml, which the Bazel Central Registry builds, and a program that includes the public
# paths ("tpp/link.hpp", "link/drivers/udp/udp.hpp"). A package of a module that loads a dev-only repository, or a header that only the
# repository's own include paths reach, fails here and not in the member's own tests.
# Usage: tools/check_consumer.sh   BAZEL names the command (default bazelisk); the work folder and its output base are removed at the end.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bz="${BAZEL:-bazelisk}"
work=$(mktemp -d)
cleanup() {
  (cd "$work" && "$bz" shutdown > /dev/null 2>&1) || true
  base=$(cat "$work/.base" 2> /dev/null || true)
  case "$base" in /*/*) chmod -R u+w "$base" 2> /dev/null || true; rm -rf "$base" ;; esac
  rm -rf "$work"
}
trap cleanup EXIT

cp "$root/.bazelversion" "$work/.bazelversion"
{
  echo 'module(name = "consumer")'
  echo 'bazel_dep(name = "rules_cc", version = "0.2.31")'
  for m in link updates firmware; do
    echo "bazel_dep(name = \"tpp_runtime_cc.$m\", version = \"0.0.0\")"
    echo "local_path_override(module_name = \"tpp_runtime_cc.$m\", path = \"$root/$m\")"
  done
} > "$work/MODULE.bazel"
cat > "$work/BUILD.bazel" << 'BUILD'
load("@rules_cc//cc:defs.bzl", "cc_binary")

cc_binary(
    name = "app",
    srcs = ["app.cc"],
    cxxopts = ["-std=c++20"],
    deps = [
        "@tpp_runtime_cc.link//:cpp",
        "@tpp_runtime_cc.link//drivers/udp:cpp",
        "@tpp_runtime_cc.link//platforms:os",
    ],
)
BUILD
printf '#include "link/drivers/udp/udp.hpp"\n#include "tpp/link.hpp"\nint main() { return 0; }\n' > "$work/app.cc"

targets=()
while IFS= read -r t; do targets+=("$t"); done < <(sed -nE "s/^      - '(@[^']+)'$/\1/p" "$root"/.bcr/*/presubmit.yml)
[ "${#targets[@]}" -gt 0 ] || { echo "FAIL: no build_targets in .bcr/*/presubmit.yml"; exit 1; }
(cd "$work" && "$bz" info output_base > .base 2> /dev/null) || true
if (cd "$work" && "$bz" build //:app "${targets[@]}"); then
  echo "PASS: a project that depends on the three modules builds ${#targets[@]} targets of the presubmit and a program over the public paths"
else
  echo "FAIL: a project that depends on the modules does not build (above)"
  exit 1
fi
