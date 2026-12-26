#!/usr/bin/env bash
# Checks that the state of a member's C core stays inside its budget on 32 bits. The _Static_assert lines of the state
# header (STATE_HEADER in MEMBER/checks.conf) fire when it does not, so this compiles that header with
# "clang -target armv7m-none-eabi -fsyntax-only" for the counters macro (CORE_COUNTERS) 0 and 1. A control then lowers the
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

compile() { # INCLUDE_ROOT COUNTERS
  printf '#include "%s"\n' "$STATE_HEADER" |
    "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -fsyntax-only -D"$CORE_COUNTERS"="$2" -I "$1" -x c - 2>&1
}

status=0
for counters in 0 1; do
  if out=$(compile "$root/$member/include" "$counters"); then
    echo "PASS: state inside the budget on 32 bits, $CORE_COUNTERS $counters"
  else
    echo "FAIL: state over the budget, $CORE_COUNTERS $counters"
    echo "$out"
    status=1
  fi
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
  out=$(compile "$work/include" "$counters" || true)
  if [[ "$out" == *"$STATE_MARK"* ]]; then
    echo "PASS: control with lower budgets fires the assert, $CORE_COUNTERS $counters"
  else
    echo "FAIL: control did not fire the assert, $CORE_COUNTERS $counters"
    status=1
  fi
done
exit "$status"
