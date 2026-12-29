#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The case bounds of the starter README for the host in C (starter_host_test) against a device of this repository (C or C++), over UDP on 127.0.0.1 on ports that
# run_starter_cross_common.sh chooses. The same script and checks run the Go host through run_starter_go_cross.sh (the second argument bounds).
# Usage: run_starter_bounds.sh DEVICE HOST
set -u
# shellcheck disable=SC2034 # device, host, label and case_name are read by run_starter_cross_common.sh
device=$1
host=$2
label=C
case_name=bounds
rr_refusals=2   # the host in C sends a count of 0 and of 61, not -1: the encoder of its request is sized for the bounds of the proto (host_bounds.c)
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
# shellcheck source=run_starter_cross_common.sh
. "$here/run_starter_cross_common.sh"
