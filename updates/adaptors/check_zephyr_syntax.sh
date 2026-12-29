#!/bin/sh
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Syntax check of the Zephyr adaptor: arm-zephyr-eabi-gcc -fsyntax-only -Wall -Wextra for Cortex-M4 against the REAL headers of the Zephyr tree for mcuboot.h, flash_img.h,
# flash_map.h, kvss/nvs.h, drivers/hwinfo.h, sys/reboot.h and psa/crypto.h. The tree has no generated files (autoconf.h, devicetree, syscalls), so a hand-made autoconf.h and
# small stand-ins for zephyr/kernel.h, device.h, devicetree.h, drivers/flash.h and the generated syscall wrappers are made in a temporary folder: what they stand in for
# (the kernel, the devicetree, the flash driver) is NOT checked, and a name that the stand-ins hide would pass. It does not link and does not run. Status 3: no compiler or tree.
# Usage: check_zephyr_syntax.sh [toolchains folder with zephyr/ and zephyr/zephyr-sdk-*]
ZT="${1:-$(cd "$(dirname "$0")/../../.." && pwd)/.toolchains/zephyr}"
CC="$(ls "$ZT"/zephyr-sdk-*/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gcc 2>/dev/null | head -1)"
[ -n "$CC" ] && [ -f "$ZT/zephyr/include/zephyr/dfu/mcuboot.h" ] || { echo "SKIPPED: no Zephyr compiler or tree (status 3)"; exit 3; }
HERE="$(cd "$(dirname "$0")" && pwd)"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/zephyr/drivers" "$T/zephyr/syscalls"
printf '%s\n' '#define CONFIG_BOOTLOADER_MCUBOOT 1' '#define CONFIG_IMG_MANAGER 1' '#define CONFIG_STREAM_FLASH_ERASE 1' '#define CONFIG_IMG_BLOCK_BUF_SIZE 512' \
  '#define CONFIG_NVS 1' '#define CONFIG_HWINFO 1' '#define CONFIG_FLASH_MAP 1' '#define CONFIG_ARM 1' '#define CONFIG_CPU_CORTEX_M 1' > "$T/zephyr/autoconf.h"
cat > "$T/zephyr/kernel.h" <<'EOF'
#ifndef STAND_IN_KERNEL_H
#define STAND_IN_KERNEL_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <errno.h>
#include <zephyr/toolchain.h>
#include <sys/types.h>
struct k_mutex { int stand_in; };
struct device { int stand_in; };
static inline int64_t k_uptime_get(void) { return 0; }
static inline bool device_is_ready(const struct device *dev) { (void)dev; return true; }
#endif
EOF
cp "$T/zephyr/kernel.h" "$T/zephyr/device.h"
echo '#define DT_FOREACH_STATUS_OKAY(compat, fn)' > "$T/zephyr/devicetree.h"
printf '%s\n' '#include <zephyr/kernel.h>' 'struct flash_parameters { int stand_in; };' 'struct flash_pages_info { off_t start_offset; size_t size; uint32_t index; };' > "$T/zephyr/drivers/flash.h"
printf '%s\n' 'static inline int hwinfo_get_reset_cause(uint32_t *cause) { *cause = 0; return 0; }' 'static inline int hwinfo_clear_reset_cause(void) { return 0; }' > "$T/zephyr/syscalls/hwinfo.h"
: > "$T/zephyr/syscalls/flash.h"
P="$ZT/modules/crypto/tf-psa-crypto"
bad=0
for f in "$HERE"/zephyr/*.c; do
  "$CC" -fsyntax-only -std=gnu17 -Wall -Wextra -Wno-unused-function -mcpu=cortex-m4 -mthumb -D__ZEPHYR__=1 -imacros "$T/zephyr/autoconf.h" -I"$T" -I"$ZT/zephyr/include" \
    -I"$ZT/zephyr/arch/arm/include" -I"$P/include" -I"$P/dispatch/include" -I"$P/drivers/builtin/include" -I"$P/core" -I"$HERE/../include" -I"$HERE/zephyr" \
    -DTPP_UPDATES_ZEPHYR_SLOT0_ID=1 -DTPP_UPDATES_ZEPHYR_SLOT1_ID=2 "$f" || bad=1
done
[ "$bad" = 0 ] && echo "PASS: the files of zephyr/ pass -fsyntax-only -Wall -Wextra for Cortex-M4 (with stand-ins for the kernel and the devicetree; not linked, not run)"
exit "$bad"
