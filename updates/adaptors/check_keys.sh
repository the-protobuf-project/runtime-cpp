#!/bin/sh
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The build check of a key table: a product's key table must hold no test key id. Reads each file that is given, finds every TPP_UPDATES_KEY( row (keys.h) also across
# lines, and fails when the id is 4294967280 (0xFFFFFFF0) or above, or is not a number written out. Prints one line per file and the status: 0 clean, 1 a test id or an
# unreadable id, 2 a file that is not there or that has no row at all (an empty table is a mistake: a product without keys takes no update, but says so elsewhere).
# Usage: check_keys.sh <file>...    The first line that fails is named with the file and the text of the id.
MIN=4294967280
[ "$#" -gt 0 ] || { echo "usage: check_keys.sh <key table file>..."; exit 2; }
status=0
for f in "$@"; do
  [ -f "$f" ] || { echo "FAIL: $f is not a file"; status=2; continue; }
  rows="$(tr '\n' ' ' < "$f" | grep -o 'TPP_UPDATES_KEY([^,)]*[,)]' | sed 's/^TPP_UPDATES_KEY(//; s/[,)]$//')"
  [ -n "$rows" ] || { echo "FAIL: $f has no TPP_UPDATES_KEY row"; status=2; continue; }
  n=0
  while IFS= read -r raw; do
    id="$(printf '%s' "$raw" | tr -d ' \t' | sed 's/[uUlL]*$//')"
    case "$id" in
      0[xX][0-9a-fA-F]*|[0-9]*) ;;
      *) echo "FAIL: $f: the key id '$raw' is not a number written out"; status=1; continue ;;
    esac
    case "$id" in *[!0-9a-fA-FxX]*) echo "FAIL: $f: the key id '$raw' is not a number written out"; status=1; continue ;; esac
    n=$((n + 1))
    if [ "$((id))" -ge "$MIN" ]; then echo "FAIL: $f: key id $raw is a test key id (4294967280 and above): a product build must not hold it"; status=1; fi
  done <<EOF
$rows
EOF
  [ "$status" = 0 ] && echo "PASS: $f: $n key ids, none is a test id"
done
exit "$status"
