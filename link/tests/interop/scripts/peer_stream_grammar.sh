#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The streaming commands of linkpeer 1 as one peer answers them (docs/interop.md section 8). Usage: peer_stream_grammar.sh PEER
# A peer built without streaming cannot be initialised with a window, so this test needs streaming (needs_features).
set -eu
peer=$1
want() { echo "$out" | grep -qx -- "$1" || { echo "TEST FAILED: no line '$1'"; exit 1; }; }
# Streaming commands (docs/interop.md section 8): the optional window word, the four commands, their words and their results on a link with no call.
out=$(printf '%s\n' 'init A 40 1 4 200 2 3 4 256 7 4' 'item 1 5 aa' 'end 1 5' 'ritem 1 9 aa' 'consume 1 caller 5 1' 'consume 1 callee 9 0' 'consume 1 callee 9 1' \
  'init A 40 1 4 200 2 3 4 256 7 16' 'init A 40 1 4 200 2 3 4 256 7 4 5' 'init A 40 1 4 200 2 3 4 256 7 x' 'consume 1 both 5 1' 'consume 1 caller 5' 'item 1 5 zz' 'end 1' 'quit' | "$peer")
echo "$out"
test "$(echo "$out" | grep -c '^rc -10$')" -eq 5 || { echo "TEST FAILED: item, end, ritem and consume of a call that is not open answer rc -10"; exit 1; }
test "$(echo "$out" | grep -c '^rc -2$')" -eq 2 || { echo "TEST FAILED: consume with N 0 and a window of 16 answer rc -2"; exit 1; }
want 'err usage: init takes 10 or 11 arguments'
want "err bad number 'x'"
want "err bad side 'both'"
want 'err usage: consume takes 4 arguments'
want "err bad hex 'zz'"
want 'err usage: end takes 2 arguments'
echo "TEST OK"