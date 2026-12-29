#!/bin/sh
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Syntax check of the ESP-IDF adaptor: the compiler of ESP-IDF with -fsyntax-only -Wall -Wextra against the headers of the framework-espidf package, with a hand-made
# sdkconfig.h (only CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE). It does not compile for a target, does not link and does not run. Status 3: no compiler or no headers.
# Usage: check_esp_syntax.sh [framework-espidf folder] [compiler folder]
FW="${1:-$HOME/.platformio/packages/framework-espidf}/components"
BIN="${2:-$HOME/.platformio/packages/toolchain-xtensa-esp-elf}/bin"
CC="$BIN/xtensa-esp32s3-elf-gcc"
[ -x "$CC" ] || CC="$BIN/xtensa-esp-elf-gcc"
[ -x "$CC" ] && [ -d "$FW/app_update" ] || { echo "SKIPPED: no ESP-IDF compiler or headers (status 3)"; exit 3; }
HERE="$(cd "$(dirname "$0")" && pwd)"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
echo '#define CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE 1' > "$T/sdkconfig.h"
INC=""
for d in "$FW"/*/include "$FW"/*/include/* "$FW"/esp_system/port/include "$FW"/mbedtls/port/include "$FW"/mbedtls/mbedtls/tf-psa-crypto/include "$FW"/mbedtls/mbedtls/tf-psa-crypto/drivers/builtin/include "$FW"/mbedtls/mbedtls/include \
         "$FW"/freertos/config/include "$FW"/esp_hw_support/include/soc "$FW"/soc/esp32s3/include "$FW"/esp_rom/esp32s3 "$FW"/xtensa/esp32s3/include "$FW"/xtensa/include "$FW"/esp_hw_support/etm/include; do
  case "$d" in "$FW"/linux/*|"$FW"/esp_system/include/esp_private*) continue ;; esac # the linux component is for the host build of ESP-IDF
  [ -d "$d" ] && INC="$INC -isystem $d"
done
bad=0
for f in "$HERE"/esp-idf/*.c; do
  # shellcheck disable=SC2086
  "$CC" -fsyntax-only -std=gnu17 -Wall -Wextra -I"$T" -I"$HERE" -I"$HERE/esp-idf" -I"$HERE/../include" $INC "$f" || bad=1
done
[ "$bad" = 0 ] && echo "PASS: the files of esp-idf/ pass -fsyntax-only -Wall -Wextra (not compiled for a target, not linked, not run)"
exit "$bad"
