#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Clean-clone check: clones this repository and a checkout of the link repository side by side into a temporary folder,
# runs the set-up lines of docs/guides/install.md, then its quick check, and cleans up. It guards what a new user or CI does first: the
# lines are read from the guide between the marker comments, so the documented lines are the tested lines.
#   <!-- clean-clone:setup -->  ...  <!-- /clean-clone:setup -->   a fenced block of shell lines, run in the clone
#   <!-- clean-clone:check -->  ...  <!-- /clean-clone:check -->   a fenced block with the quick check
# Only committed files are tested: the clone is made with git, so commit the guide and the Bazel files first.
# Usage: tools/check_clean_clone.sh LINK_DIR [LINK_REV]
#   LINK_DIR   a checkout of https://github.com/the-protobuf-project/link (it is cloned; it is never changed)
#   LINK_REV   the commit of it to test (default: the HEAD of LINK_DIR)
# USE_BAZEL_VERSION is passed to Bazelisk, so USE_BAZEL_VERSION=8.9.0 tools/check_clean_clone.sh ../link tries Bazel 8.
# It needs git, bazelisk and what the guide asks for (a C++ compiler or a JDK). It changes nothing outside the temporary
# folder and the Bazel output base of the clone, and it removes both at the end (bazelisk shutdown first).
set -euo pipefail

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
  echo "usage: tools/check_clean_clone.sh LINK_DIR [LINK_REV]" >&2
  exit 2
fi
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
name="$(basename "$here")"
link_dir="$(cd "$1" && pwd -P)"
link_rev="${2:-}"

tmp="$(mktemp -d "${TMPDIR:-/tmp}/clean-clone.XXXXXX")"
clone="$tmp/$name"

# Stops the server of the clone and removes its output base and the temporary folder, whatever the result.
cleanup() {
  local status=$? base=""
  if [ -d "$clone" ]; then
    base="$(cd "$clone" && bazelisk info output_base 2>/dev/null)" || base=""
    (cd "$clone" && bazelisk shutdown >/dev/null 2>&1) || true
  fi
  case "$base" in
    /*/*) chmod -R u+w "$base" 2>/dev/null || true; rm -rf "$base" ;;
  esac
  chmod -R u+w "$tmp" 2>/dev/null || true
  rm -rf "$tmp"
  exit "$status"
}
trap cleanup EXIT

# The shell lines of one marked block of the guide of the clone, without the fences and the comment lines.
section() {
  awk -v tag="$1" '
    $0 == "<!-- clean-clone:" tag " -->" { on = 1; next }
    $0 == "<!-- /clean-clone:" tag " -->" { on = 0 }
    on && $0 !~ /^```/ && $0 !~ /^[[:space:]]*#/ && $0 !~ /^[[:space:]]*$/
  ' "$clone/docs/guides/install.md"
}

started=$SECONDS
git clone --quiet --no-hardlinks "$here" "$clone"
git clone --quiet --no-hardlinks "$link_dir" "$tmp/link"
if [ -n "$link_rev" ]; then git -C "$tmp/link" checkout --quiet "$link_rev"; fi
echo "clean clone: $name at $(git -C "$clone" rev-parse --short HEAD), link at $(git -C "$tmp/link" rev-parse --short HEAD)"
echo "bazel: ${USE_BAZEL_VERSION:-the one of .bazelversion}"

setup="$(section setup)"
check="$(section check)"
if [ -z "$setup" ] || [ -z "$check" ]; then
  echo "FAIL: docs/guides/install.md has no clean-clone:setup or clean-clone:check block" >&2
  exit 1
fi

echo "--- set-up (from docs/guides/install.md)"
echo "$setup"
(cd "$clone" && bash -euo pipefail -c "$setup")
echo "--- quick check (from docs/guides/install.md)"
echo "$check"
(cd "$clone" && bash -euo pipefail -c "$check")
echo "PASS: clean clone of $name, set-up and quick check, $((SECONDS - started)) s"
