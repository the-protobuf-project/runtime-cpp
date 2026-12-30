#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Runs check_no_alloc.sh over the .a files among the given paths ($1 is the check).
set -euo pipefail
check="$1"; shift
archives=()
for f in "$@"; do
  case "$f" in *.a) archives+=("$f");; esac
done
[ "${#archives[@]}" -gt 0 ] || { echo "no archive given" >&2; exit 1; }
exec "$check" "${archives[@]}"
