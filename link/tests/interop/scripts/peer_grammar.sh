#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The grammar of linkpeer 1 as one peer answers it. Usage: peer_grammar.sh PEER
set -eu
peer=$1
out=$(printf '%s\n' 'bogus' 'up 5' 'init A 24 1 4 200 2 3 4 256 7' 'init A 24 1 4' 'poll 5' 'up 5' 'poll 5' 'deadline' 'rx 6 zz' 'rx 6 00' 'ping 6 1' 'set_mtu 7 30' 'close 8' 'counters' 'restart 9' 'quit' | "$peer")
echo "$out"
want() { echo "$out" | grep -qx -- "$1" || { echo "TEST FAILED: no line '$1'"; exit 1; }; }
want 'linkpeer 1'
want "err unknown command 'bogus'"
want 'err not initialised'
want 'err usage: init takes 10 or 11 arguments'
want "err bad hex 'zz'"
want 'none'
want 'rc -6'
test "$(echo "$out" | grep -c '^unit ')" -ge 1 || { echo "TEST FAILED: no unit after up"; exit 1; }
test "$(echo "$out" | grep -c '^counters ')" -eq 1
test "$(echo "$out" | grep -c '^ok$')" -ge 8
test "$(echo "$out" | tail -n 1)" = ok
# Numbers, flags, spaces and a refused init (docs/interop.md sections 1 to 3).
out=$(printf '%s\n' 'init A 40 0 4 200 2 3 4 256 7' 'init A 40 16 4 200 2 3 4 256 7' 'init A 10 1 4 200 2 3 4 256 7' 'poll 1' 'init A 40 1 4 200 2 3 4 256 7' 'up 1000' \
  'init A 40 1 4 200 2 3 4 70000 7' 'poll 1000' 'up  1' ' up 1' 'up 1 ' 'up 9223372036854775808' 'up +1' 'publish 1 4294967296 32 be 1 aa' 'up 0001' $'up 1\r' $'up 1\r\r' 'quit' | "$peer")
echo "$out"
test "$(echo "$out" | grep -c '^err bad flags ')" -eq 2
test "$(echo "$out" | grep -c '^err empty word')" -eq 3
want "err time too large '9223372036854775808'"
want "err bad number '+1'"
want "err number too large '4294967296'"
test "$(echo "$out" | grep -c '^rc -2$')" -eq 2 || { echo "TEST FAILED: a refused init answers rc -2"; exit 1; }
test "$(echo "$out" | grep -c '^err not initialised$')" -eq 1 || { echo "TEST FAILED: a refused first init leaves the peer not initialised"; exit 1; }
test "$(echo "$out" | grep -c '^unit ')" -eq 1 || { echo "TEST FAILED: a refused init must keep the link that was up"; exit 1; }
test "$(echo "$out" | grep -c '^err bad number')" -eq 2
echo "TEST OK"
