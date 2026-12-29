#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The members of this repository, from tools/members.txt (one name per line; blank lines and # lines are skipped).
# Usage: tools/members.sh            the names, one per line
#        tools/members.sh --json     a JSON array of the names
#        tools/members.sh --cross    a JSON matrix {"include": [{"member", "config"}]} from CROSS_CONFIGS of each member's checks.conf;
#                                    a member without a checks.conf, or whose checks.conf has no CROSS_CONFIGS, adds nothing
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
members=()
while IFS= read -r line; do
  line="${line%%#*}"
  line="${line//[[:space:]]/}"
  [ -n "$line" ] && members+=("$line")
done < "$root/tools/members.txt"

case "${1:-}" in
  "") printf '%s\n' "${members[@]}" ;;
  --json) printf '%s\n' "${members[@]}" | awk 'BEGIN { printf "[" } { printf "%s\"%s\"", (NR > 1 ? "," : ""), $0 } END { print "]" }' ;;
  --cross)
    sep=""
    printf '{"include":['
    for m in "${members[@]}"; do
      CROSS_CONFIGS=()
      [ -f "$root/$m/checks.conf" ] || continue
      # shellcheck disable=SC1090
      . "$root/$m/checks.conf"
      for c in "${CROSS_CONFIGS[@]}"; do printf '%s{"member":"%s","config":"%s"}' "$sep" "$m" "$c"; sep=","; done
    done
    printf ']}\n'
    ;;
  *) echo "usage: members.sh [--json | --cross]" >&2; exit 2 ;;
esac
