#!/usr/bin/env bash
# The grammar of linkpeer 1, real-time profile, as one peer answers it. Usage: peer_rt_grammar.sh PEER
set -eu
peer=$1
port=$((20000 + RANDOM % 20000))
out=$(printf '%s\n' 'bogus' 'up 0' 'publish 0 1 32 ack 7 aa' 'init A 24 1 4 200 2 3 4 256 7' 'publish 0 1 32 ack' 'publish 0 1 32 be 9 zz' 'ping 0 x' 'counters' 'quit' |
  "$peer" --udp "$port" $((port + 1)))
rc=$?
echo "$out"
want() { echo "$out" | grep -qx -- "$1" || { echo "TEST FAILED: no line '$1'"; exit 1; }; }
want 'linkpeer 1'
want "err unknown command 'bogus' (not in the real-time profile)"
want "err unknown command 'up' (not in the real-time profile)"
want 'err not initialised'
want 'err usage: publish takes 6 arguments'
want "err bad hex 'zz'"
want "err bad number 'x'"
test "$(echo "$out" | grep -c '^counters ')" -eq 2 || { echo "TEST FAILED: want one counters line on request and one at quit"; exit 1; }
! echo "$out" | grep -qx -e 'ok' -e 'rc [-0-9]*' || { echo "TEST FAILED: the real-time profile has no rc and ok lines"; exit 1; }
test "$(echo "$out" | tail -n 1)" = bye || { echo "TEST FAILED: bye is not the last line"; exit 1; }
test "$rc" -eq 0 || { echo "TEST FAILED: exit code $rc"; exit 1; }
echo "TEST OK"
