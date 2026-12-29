#!/bin/sh
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# gen.sh: makes the Link code of the test service (proto/fwtest/v1/lamp.proto) with protoc-gen-link, for role=both: one table and one service class with both sides, as link/tests/service does.
# It is run once by hand and its output is committed here (fwtest.table.hpp, fwtest/v1/lamp.service.hpp, link.lock); the tests do not run it. lamp.types.hpp is by hand.
# Needs: protoc, a protoc-gen-link binary (PLUGIN, built from the plugin folder of the link repository), the folder that holds buf/validate/validate.proto (BUFPROTO).
# The committed files were made with the plugin of the link checkout at 7aa5ca7 and libprotoc 37.0. Usage: gen.sh [OUTPUT_DIR]   (default: a new folder under /tmp)
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
PLUGIN=${PLUGIN:?set PLUGIN to the protoc-gen-link binary}
BUFPROTO=${BUFPROTO:?set BUFPROTO to the folder that holds buf/validate/validate.proto}
OUT=${1:-$(mktemp -d)}
mkdir -p "$OUT/gen"
cd "$HERE"
protoc --plugin=protoc-gen-link="$PLUGIN" -I proto -I "$BUFPROTO" --link_out="$OUT/gen" \
  --link_opt=target=cpp,config=link.yaml,lock=link.lock,lock_mode=check,api=service,role=both,c_include=fwtest/v1/lamp.proto=fwtest/v1/lamp.types.hpp proto/fwtest/v1/lamp.proto
echo "generated into $OUT/gen: compare with the committed files (the .link.hpp is not used by the tests)"
