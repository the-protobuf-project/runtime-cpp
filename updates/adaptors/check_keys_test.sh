#!/bin/sh
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Test of check_keys.sh: a clean table passes; the first test id (4294967280), a hex test id, the last id, an id over two lines and a name each fail; a table of ids just
# below the limit passes. Usage: check_keys_test.sh <path of check_keys.sh>
CK="$1"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
fail=0
say() { printf '%s\n' "$1"; }
expect() { # status file...
  want="$1"; shift
  "$CK" "$@" > "$T/out" 2>&1; got=$?
  if [ "$got" != "$want" ]; then say "FAIL: wanted status $want, got $got for $*"; cat "$T/out"; fail=1; fi
}
say 'static const tpp_updates_key_entry k[] = { TPP_UPDATES_KEY(1, 2, a, 32), TPP_UPDATES_KEY(0xFFFFFFEF, 2, b, 32), TPP_UPDATES_KEY(4294967279u, 2, c, 32) };' > "$T/ok.h"
say 'TPP_UPDATES_KEY(4294967280, 2, a, 32)' > "$T/first.h"
say 'TPP_UPDATES_KEY(0xFFFFFFF0u, 2, a, 32)' > "$T/hex.h"
say 'TPP_UPDATES_KEY(0xFFFFFFFF, 2, a, 32)' > "$T/last.h"
printf 'TPP_UPDATES_KEY(\n    4294967295,\n    2, a, 32)\n' > "$T/lines.h"
say 'TPP_UPDATES_KEY(MY_KEY_ID, 2, a, 32)' > "$T/name.h"
say 'TPP_UPDATES_KEY(1, 2, a, 32), TPP_UPDATES_KEY(0xFFFFFFF5, 2, b, 32)' > "$T/second.h"
say '/* no rows */' > "$T/none.h"
expect 0 "$T/ok.h"
expect 1 "$T/first.h"
expect 1 "$T/hex.h"
expect 1 "$T/last.h"
expect 1 "$T/lines.h"
expect 1 "$T/name.h"
expect 1 "$T/second.h"
expect 2 "$T/none.h"
expect 2 "$T/absent.h"
expect 1 "$T/ok.h" "$T/first.h"
if [ "$fail" = 0 ]; then say "PASS: check_keys_test (10 cases)"; fi
exit "$fail"
