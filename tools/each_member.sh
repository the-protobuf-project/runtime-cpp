#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Runs one command in the folder of every member (tools/members.txt), each a Bazel module and workspace of its own, and fails when one of them
# fails; it runs them all first. The labels of the command are the member's own (//... in link is every target of tpp_runtime_cc.link).
# The user.bazelrc of the root applies in every member (each member's .bazelrc imports it): CI writes its lines there, with absolute paths.
# Usage: tools/each_member.sh COMMAND...   e.g. tools/each_member.sh bazelisk test --config=hermetic //...
set -euo pipefail

[ "$#" -gt 0 ] || { echo "usage: each_member.sh COMMAND..." >&2; exit 2; }
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
failed=()
while IFS= read -r m; do
  [ -f "$root/$m/MODULE.bazel" ] || continue # a member that is no Bazel module yet has nothing to run
  echo "::group::$m: $*"
  if ! (cd "$root/$m" && "$@"); then failed+=("$m"); fi
  echo "::endgroup::"
done < <("$root/tools/members.sh")
if [ "${#failed[@]}" -gt 0 ]; then echo "FAIL: $* in ${failed[*]}"; exit 1; fi
echo "PASS: $* in every member"
