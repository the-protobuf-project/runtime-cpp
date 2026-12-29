#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Runs the function cases of the MQTT 5 binding (vectors/pending/mqtt.linkvec of the link repository, spec.md 4.7) against the rules of the driver.
# Usage: vec_mqtt_test.sh VEC_RUN   The file: TPP_MQTT_VECTORS, else the link checkout next to this repository. Without it: a note and a pass, unless TPP_LINK_REQUIRE=1.
set -u
runner=$1
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
file=${TPP_MQTT_VECTORS:-$here/../../../../../link/vectors/pending/mqtt.linkvec}
if [ ! -f "$file" ]; then
  echo "NOTE: no mqtt.linkvec ($file): the rules were compared with nothing"
  [ "${TPP_LINK_REQUIRE:-0}" = 1 ] && exit 1
  exit 0
fi
"$runner" "$file"
