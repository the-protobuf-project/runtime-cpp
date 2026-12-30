#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Points Bazel at a checkout of the link repository (the plugin and its vectors, the module tpp_link) in the members that use it.
# Usage: link_checkout.sh DIR   writes "common --override_module=tpp_link=DIR" into the user.bazelrc of each member whose MODULE.bazel
# names tpp_link (link and updates today). Not into the root user.bazelrc, which every member reads: Bazel refuses an override of a module
# that the root module does not use, so firmware would not build.
set -euo pipefail
[ $# -eq 1 ] || { echo "usage: link_checkout.sh DIR" >&2; exit 2; }
dir=$(cd "$1" && pwd)
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
for m in $("$root/tools/members.sh"); do
  grep -q '"tpp_link"' "$root/$m/MODULE.bazel" || continue
  echo "common --override_module=tpp_link=$dir" > "$root/$m/user.bazelrc"  # the whole file: run it again and nothing doubles
  echo "$m/user.bazelrc: tpp_link is $dir"
done
