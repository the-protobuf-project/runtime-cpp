#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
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
# Q231: quit before init prints zero counters and bye. Q229: FLAGS other than 1 is err. Q223: after close every command ends at once.
out=$(printf '%s\n' 'counters' 'quit' | "$peer" --udp "$port" $((port + 1)))
test "$(echo "$out" | tail -n 2 | tr '\n' '|')" = 'counters 0 0 0 0 0 0 0 0 0 0|bye|' || { echo "TEST FAILED: quit before init"; exit 1; }
out=$(printf '%s\n' 'init A 24 3 4 200 2 3 4 256 7' 'init A 24 1 4 200 2 3 4 256 7' 'close 0' 'publish 0 1 32 ack 1 aa' 'publish 0 1 32 be 2 aa' 'call 0 1 32 99 3 aa' 'ping 0 4' 'quit' |
  "$peer" --udp "$port" $((port + 1)))
for l in 'err init failed: FLAGS must be 1 over UDP' 'done 1 14' 'refused 2 -6' 'result 3 14 -' 'done 4 14'; do want "$l"; done
# Q220: exactly --udp LOCAL PEER [--bad PROFILE]; anything else exits 2 with no banner.
for args in '--udp' '--udp 0 5' '--udp 5 65536' '--udp 5 x' '--udp 5 6 extra' '--bad mild' '--bad mild --udp 5 6' '--udp 5 6 --bad nope' '--udp 5 6 --bad' '--udp 5 6 --udp 7 8' 'extra --udp 5 6'; do
  rc=0
  out=$("$peer" $args </dev/null 2>/dev/null) || rc=$?
  test "$rc" -eq 2 && test -z "$out" || { echo "TEST FAILED: '$args' exits $rc with '$out'"; exit 1; }
done
"$peer" --udp "$port" $((port + 1)) --bad mild </dev/null | grep -qx bye || { echo "TEST FAILED: --bad mild"; exit 1; }
echo "TEST OK"
