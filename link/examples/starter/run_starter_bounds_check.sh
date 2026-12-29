#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# shellcheck disable=SC2154 # transcript, label and the functions come from run_starter_cross_common.sh, which sources this file and ends here
# The transcript of the case bounds (starter README, "The one cross-language case"): the host says "host: bounds N: ok" for N = 1 to 12 and "host: bounds passed"; the device
# says "device: interval N ms" for the three accepted intervals only (steps 1 to 3: 1000, 60000, 100 ms, in this order) and "device: refused CALL" for every refusal: four of
# ConfigureReporting (steps 4, 5 and the two of 6) and three of ReplayReadings (0, -1 and 61 of step 11): rr_refusals, 3 unless the script of the host sets another number (the
# host in C cannot encode a count of -1, so it sends two). A device that changed a value, or a host that skipped a step, fails here.
for n in 1 2 3 4 5 6 7 8 9 10 11 12; do need "host: bounds $n: ok"; done
need "host: bounds passed"
accepted=$(grep '^device: interval ' "$transcript" | sed 's/^device: //' | tr '\n' ',')
[ "$accepted" = "interval 1000 ms,interval 60000 ms,interval 100 ms," ] || fail "the device must say the intervals 1000, 60000 and 100 ms, in this order, and no other: '$accepted'"
count() { grep -cFx -- "$1" "$transcript"; }
[ "$(count "device: refused ConfigureReporting")" -eq 4 ] || fail "the device must refuse ConfigureReporting 4 times: $(count "device: refused ConfigureReporting")"
rr=${rr_refusals:-3}
[ "$(count "device: refused ReplayReadings")" -eq "$rr" ] || fail "the device must refuse ReplayReadings $rr times: $(count "device: refused ReplayReadings")"
echo "TEST OK: the case bounds, the device (C or C++) and the host ($label): 12 steps ok, 3 intervals accepted, 4 + $rr refusals, nothing changed"
cat "$transcript"
exit 0
