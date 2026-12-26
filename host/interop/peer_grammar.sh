#!/usr/bin/env bash
# The grammar of linkpeer 1 as one peer answers it. Usage: peer_grammar.sh PEER
set -eu
peer=$1
out=$(printf '%s\n' 'bogus' 'up 5' 'init A 24 1 4 200 2 3 4 256 7' 'init A 24 1 4' 'poll 5' 'up 5' 'poll 5' 'deadline' 'rx 6 zz' 'rx 6 00' 'ping 6 1' 'set_mtu 7 30' 'close 8' 'counters' 'restart 9' 'quit' | "$peer")
echo "$out"
want() { echo "$out" | grep -qx -- "$1" || { echo "TEST FAILED: no line '$1'"; exit 1; }; }
want 'linkpeer 1'
want "err unknown command 'bogus'"
want 'err not initialised'
want 'err usage: init takes 10 arguments'
want "err bad hex 'zz'"
want 'none'
want 'rc -6'
test "$(echo "$out" | grep -c '^unit ')" -ge 1 || { echo "TEST FAILED: no unit after up"; exit 1; }
test "$(echo "$out" | grep -c '^counters ')" -eq 1
test "$(echo "$out" | grep -c '^ok$')" -ge 8
test "$(echo "$out" | tail -n 1)" = ok
echo "TEST OK"
