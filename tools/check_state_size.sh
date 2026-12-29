#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Checks that the state of a member's C core stays inside its budget on 32 bits. The _Static_assert lines of the state
# header (STATE_HEADER in MEMBER/checks.conf) fire when it does not, so this compiles that header with
# "clang -target armv7m-none-eabi -fsyntax-only" for the counters macro (CORE_COUNTERS) 0 and 1, each with every 0/1 combination of the
# macros in CORE_OPTIONS (checks.conf; optional), so a feature that is built out is checked as well as one that is built in. A control then lowers the
# budgets in a copy (the sed edits STATE_CONTROL) and expects the compile to fail with STATE_MARK, so a passing run proves
# the assert is live.
# Usage: tools/check_state_size.sh MEMBER      Set CLANG to use another compiler (default clang).
set -euo pipefail

member="${1:?usage: check_state_size.sh MEMBER}"
root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
clang="${CLANG:-clang}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

options=()
if [[ -n "${CORE_OPTIONS+x}" ]]; then options=("${CORE_OPTIONS[@]}"); fi

settings() { # COUNTERS MASK: the -D arguments and a label; bit i of MASK is the value of option i
  defs=("-D$CORE_COUNTERS=$1")
  label="$CORE_COUNTERS $1"
  for i in "${!options[@]}"; do
    defs+=("-D${options[$i]}=$(((${2} >> i) & 1))")
    label+=", ${options[$i]} $(((${2} >> i) & 1))"
  done
}

compile() { # INCLUDE_ROOT: with the defs that settings set (in the caller, so that label stays visible there)
  printf '#include "%s"\n' "$STATE_HEADER" |
    "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -fsyntax-only "${defs[@]}" -I "$1" -x c - 2>&1
}

combos=$((1 << ${#options[@]}))
status=0
for counters in 0 1; do
  for ((mask = 0; mask < combos; mask++)); do
    settings "$counters" "$mask"
    if out=$(compile "$root/$member/include"); then
      echo "PASS: state inside the budget on 32 bits, $label"
    else
      echo "FAIL: state over the budget, $label"
      echo "$out"
      status=1
    fi
  done
done

# Control: the same compile with smaller budgets must fail on the assert.
cp -R "$root/$member/include" "$work/include"
state="$work/include/$STATE_HEADER"
sed "${STATE_CONTROL[@]}" "$root/$member/include/$STATE_HEADER" > "$state"
if cmp -s "$state" "$root/$member/include/$STATE_HEADER"; then
  echo "FAIL: control could not lower the budgets in $STATE_HEADER (the enum changed; update STATE_CONTROL in $member/checks.conf)"
  exit 1
fi
for counters in 0 1; do
  for ((mask = 0; mask < combos; mask++)); do
    settings "$counters" "$mask"
    out=$(compile "$work/include" || true)
    if [[ "$out" == *"$STATE_MARK"* ]]; then
      echo "PASS: control with lower budgets fires the assert, $label"
    else
      echo "FAIL: control did not fire the assert, $label"
      status=1
    fi
  done
done
exit "$status"
