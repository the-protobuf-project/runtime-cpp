#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The CAN mode of the real-time profile as one peer answers it. Usage: peer_can_grammar.sh PEER
# "--can-udp LOCAL PEER [--fd]": the init line takes FLAGS 5 and nothing else; the command lines that are not this exit 2 with no banner.
set -eu
peer=$1
port=$((20000 + RANDOM % 20000))
out=$(printf '%s\n' 'init A 244 1 4 200 2 3 4 256 7' 'init A 244 3 4 200 2 3 4 256 7' 'init A 20 5 4 200 2 3 4 256 7' 'init A 244 5 4 200 2 3 4 256 7' 'init A 244 5 4 200 2 3 4 256 7' 'counters' 'quit' |
  "$peer" --can-udp "$port" $((port + 1)) 2> /tmp/peer_can_stderr.$$)
rc=$?
echo "$out"
want() { echo "$out" | grep -qx -- "$1" || { echo "TEST FAILED: no line '$1'"; exit 1; }; }
want 'linkpeer 1'
test "$(echo "$out" | grep -cx 'err init failed: FLAGS must be 5 over CAN frames')" -eq 2 || { echo "TEST FAILED: FLAGS 1 and 3 are refused with the line of the Go peer"; exit 1; }
echo "$out" | grep -q '^err init refused with ' || { echo "TEST FAILED: a unit of 20 bytes is refused"; exit 1; }
want 'err already initialised'
test "$(echo "$out" | grep -c '^counters ')" -eq 2 || { echo "TEST FAILED: want one counters line on request and one at quit"; exit 1; }
test "$(echo "$out" | tail -n 1)" = bye || { echo "TEST FAILED: bye is not the last line"; exit 1; }
grep -q '^can-counters bad_frame 0 ' /tmp/peer_can_stderr.$$ || { echo "TEST FAILED: no can-counters line on stderr"; cat /tmp/peer_can_stderr.$$; exit 1; }
rm -f /tmp/peer_can_stderr.$$
test "$rc" -eq 0 || { echo "TEST FAILED: exit code $rc"; exit 1; }
# Exactly --can-udp LOCAL PEER [--fd]; anything else exits 2 with no banner (the same as the Go peer).
for args in '--can-udp' '--can-udp 4000' '--can-udp 0 5' '--can-udp 5 65536' '--can-udp 5 6 --fd x' '--can-udp 5 6 --bad mild' '--can-udp 5 6 fd' '--fd' '--udp 5 6 --fd' '--can-udp 5 6 --can-udp 7 8'; do
  rc=0
  out=$("$peer" $args </dev/null 2>/dev/null) || rc=$?
  test "$rc" -eq 2 && test -z "$out" || { echo "TEST FAILED: '$args' exits $rc with '$out'"; exit 1; }
done
"$peer" --can-udp "$port" $((port + 1)) --fd </dev/null | grep -qx bye || { echo "TEST FAILED: --fd"; exit 1; }
echo "TEST OK"
