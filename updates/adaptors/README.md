<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Updates adaptors: ESP-IDF and Zephyr (source only, NOT RUN)

> **Status: source only.** Nothing here ran on a board, in QEMU or on a computer. The two adaptors were written from the headers on the machine that wrote them and were only
> syntax-checked (below). They are not linked, not flashed, and no bootloader was built. No key is created or stored by any file here. Nothing is called secure.

Each adaptor fills the platform tables of the C core ([`platform.h`](../include/tpp/updates/platform.h), [`app.h`](../include/tpp/updates/app.h), [`crypto.h`](../include/tpp/updates/crypto.h)): boot, slot,
store, clock, and the four SHA-256 members of the crypto table. The signature check (`verify`, `equal`, `sig_algs`) and the hooks are the application's: the core and the adaptors hold no
cryptography of their own. The mapping was designed in platform-map.md (docs/updates of the link repository); this is the call that each function uses in the code.

| Folder | Files | What it is built with |
| --- | --- | --- |
| [`esp-idf`](esp-idf) | `tpp_updates_esp.h`, `boot.c`, `slot.c`, `store.c`, `misc.c`, `esp_map.h`, `CMakeLists.txt` | an ESP-IDF 6 component (`EXTRA_COMPONENT_DIRS`) |
| [`zephyr`](zephyr) | `tpp_updates_zephyr.h`, `boot.c`, `slot.c`, `store.c`, `misc.c`, `zephyr_map.h`, `CMakeLists.txt`, `Kconfig` | a Zephyr module (`CONFIG_TPP_UPDATES`) |

## Trial boot is off until it is known to be on

- **ESP-IDF.** A trial boot needs `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE` in the **bootloader** (off by default in ESP-IDF). The application cannot turn it on. The adaptor follows the same option
  of the application's sdkconfig, which is right only when the bootloader came from that sdkconfig; `TPP_UPDATES_ESP_TRIAL` overrides it. With it 0 the boot table reports no trial capability and the
  device refuses every offer. A running image whose version string is not `major.minor.revision[.build]` also reports no trial capability.
- **Zephyr.** MCUboot must be built in swap mode or in direct-XIP mode with revert, and the application cannot read that: `CONFIG_TPP_UPDATES_TRIAL` (`TPP_UPDATES_ZEPHYR_TRIAL`) says it. Default off.

## Which call each function uses

| Function | ESP-IDF 6.1.0 | Zephyr 4 with MCUboot |
| --- | --- | --- |
| boot.info: slots | `esp_ota_get_running_partition`, `esp_ota_get_next_update_partition(NULL)`; the index is the subtype minus `APP_OTA_MIN` (the factory slot: UNSUPPORTED) | `boot_fetch_active_slot`; the target is the other of 0 and 1 |
| boot.info: trial | `esp_ota_get_state_partition`: PENDING_VERIFY is RUNNING_UNCONFIRMED; the boot partition not running with state NEW is PENDING; `esp_ota_get_last_invalid_partition` is the target: REVERTED | `boot_is_img_confirmed`; `mcuboot_swap_type` TEST or PERM is PENDING; REVERTED never (MCUboot does not say) |
| boot.info: version | `esp_ota_get_partition_description`, the string parsed | `boot_read_bank_header` (`sem_ver`) |
| boot.info: reset reason, tag | `esp_reset_reason`; the first 4 bytes of `esp_partition_get_sha256(running)` | `hwinfo_get_reset_cause` then `hwinfo_clear_reset_cause`, once at open; tag 0 (none) |
| boot.mark_trial | `esp_ota_set_boot_partition(target)` | `boot_request_upgrade(BOOT_UPGRADE_TEST)` |
| boot.confirm | `esp_ota_mark_app_valid_cancel_rollback` | `boot_write_img_confirmed` |
| boot.request_rollback | `esp_ota_mark_app_invalid_rollback` (no restart) | nothing, OK: MCUboot reverts at the next reset |
| boot.cancel_trial | `esp_ota_set_boot_partition(running)` (my reading, not run) | `boot_erase_img_bank(target)` (reasoned from the header, not run) |
| boot.reboot | `esp_restart` | `sys_reboot(SYS_REBOOT_COLD)` |
| slot.info | the partition: size, `erase_size`; write unit 16; can resume | `boot_get_area_trailer_status_offset` (capacity), `flash_area_get_sectors`, `flash_area_align`; cannot resume |
| slot.begin | `esp_ota_begin(OTA_WITH_SEQUENTIAL_WRITES)`; a resume is `esp_ota_resume` with the same mode (erase ahead from the offset) | `flash_img_init_id`; needs `CONFIG_STREAM_FLASH_ERASE`; a resume offset above 0 is INVALID_ARGUMENT |
| slot.write | `esp_ota_write` (the first write checks the image magic byte) | `flash_img_buffered_write(..., false)` |
| slot.sync | written rounded down to 16 | `flash_img_bytes_written` (never flushes) |
| slot.read | `esp_partition_read` | `flash_area_read` |
| slot.finish | `esp_ota_end` (the platform's check of the image; a refusal is REJECTED) | `flash_img_buffered_write(NULL, 0, true)`; MCUboot checks the signature at the next boot, so REJECTED never comes from here |
| slot.image_tag | the first 4 bytes of `esp_partition_get_sha256(target)` | 0 (none) |
| slot.erase | `esp_partition_erase_range` | `boot_erase_img_bank` |
| store (journal, history, manifest) | NVS blobs of 100 bytes (sequence number and the cell), rings of 8 and 16, `nvs_set_blob` and `nvs_commit` | NVS entries, the same layout, `nvs_write` and `nvs_read` |
| clock.now_ms | `esp_timer_get_time` divided by 1000 | `k_uptime_get` |
| crypto SHA-256 | PSA: `psa_hash_setup`, `psa_hash_update`, `psa_hash_finish` | the same |

## What a syntax check covered

`check_esp_syntax.sh` runs `xtensa-esp32s3-elf-gcc` (or `xtensa-esp-elf-gcc`) with `-fsyntax-only -Wall -Wextra` against the headers of `framework-espidf` 6.1.0 in `~/.platformio`, with a
hand-made `sdkconfig.h` (only the rollback option). `check_zephyr_syntax.sh` runs `arm-zephyr-eabi-gcc -mcpu=cortex-m4` against the real `mcuboot.h`, `flash_img.h`, `flash_map.h`,
`kvss/nvs.h`, `hwinfo.h`, `reboot.h` and `psa/crypto.h` of the Zephyr tree under `.toolchains`. That tree has no generated files, so the script makes an `autoconf.h` and small stand-ins for
`zephyr/kernel.h`, `device.h`, `devicetree.h`, `drivers/flash.h` and the syscall wrappers: **what they stand in for is not checked**. Both scripts were seen to fail when a field that does not exist
was put in on purpose, and pass on the files as they are. Neither links, builds for a target or runs. Both exit 3 and say SKIPPED when the compiler or the tree is not there.

## What is not known, and what to check first on a bench

- **ESP-IDF.** The trial boot and the roll back (Q14); `cancel_trial` (`esp_ota_set_boot_partition` of the running slot); that `esp_ota_resume` with `OTA_WITH_SEQUENTIAL_WRITES` erases
  ahead from the offset (read in `esp_ota_ops.c`, not run); that `nvs_set_blob` plus `nvs_commit` replaces a blob whole or not at all (the NVS documentation, not read here); that
  `sizeof(psa_hash_operation_t)` is at most `TPP_UPDATES_SHA256_CTX_MAX` (256; the core refuses a larger one at init). The mbedtls sources of the ESP-IDF tree here are an empty submodule: the PSA names come from `tf-psa-crypto/include`.
  Anti-rollback is not used (no eFuse is touched).
- **Zephyr.** MCUboot's own handling was not read (the bootloader tree is not on this machine). `boot_erase_img_bank` as the cancel; that `flash_area_get_sectors` with one entry returns the
  first sector (the header says -ENOMEM when more); the NVS ids 0x7400 to 0x7440 are free in the application; the Kconfig names are from the headers, not from a build. MCUboot's SMP image upload and this
  service must not both be on one device. No resume (flash_img has no offset), so an interrupted upload begins again at 0.
- **Both.** The store was never cut at an instant; the cut tests of tests.md section 3 run on the core with a fake flash, not on these files.

## The key table check

A product writes its key table with `TPP_UPDATES_KEY(id, alg, key, len)` ([`keys.h`](../include/tpp/updates/keys.h)). The test keys of the tests are the public keys of RFC 8032 section 7.1; their ids
are 4294967280 (0xFFFFFFF0) and above, and a product must not hold one. [`check_keys.sh`](check_keys.sh) reads the files it is given and fails (status 1) on an id from 4294967280 up or an id that is not a
number written out, and (status 2) on a file with no row. It is wired in three places: `bazelisk test //updates/adaptors:check_keys_test` tests the script (10 cases);
`updates_check_keys(name, tables)` of [`keys.bzl`](keys.bzl) is a target that fails the build of what depends on it; `tpp_updates_check_keys(target files...)` of
[`../CMakeLists.txt`](../CMakeLists.txt) does the same for CMake (run here: the clean table passes, a table with 0xFFFFFFF1 stops the build). The check reads the text of a file: it does not see a key id
that the application builds at run time.
