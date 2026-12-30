// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/zephyr/slot.c
 * The slot table over flash_img.h and flash_map.h. NOT RUN (see tpp_updates_zephyr.h).
 * The slot cannot resume. The slot that receives the image is the one that does not run
 * (the other of slot0_partition and slot1_partition); its trailer (MCUboot's status and
 * swap info) is not part of the capacity.
 * @ingroup updates_adaptors */
#include <errno.h>
#include <string.h>

#include <zephyr/dfu/mcuboot.h>

#include "zephyr_map.h"

#ifndef CONFIG_STREAM_FLASH_ERASE
#error \
    "the Zephyr adaptor of updates needs CONFIG_STREAM_FLASH_ERASE: the stream erases ahead of each write"
#endif

/** Slot info: the room of the other slot before MCUboot's trailer, its sector size and
 * its write unit. @param u the adaptor (a tpp_updates_zephyr) @param o the info to fill
 * @return OK, or IO */
static int32_t s_info(void *u, tpp_updates_slot_info *o) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    const uint8_t id = tpp_zephyr_area_id((uint8_t)(1u - z->running_slot));
    struct flash_sector first;
    uint32_t count = 1u;
    const ssize_t trailer = boot_get_area_trailer_status_offset(
        id); /* the room before the status area of MCUboot */
    const int rc = flash_area_get_sectors(
        id, &count, &first); /* -ENOMEM when there are more sectors than one, with the
                                first filled in */
    if (trailer <= 0 || (rc != 0 && rc != -ENOMEM) || count == 0u) {
        return TPP_UPDATES_E_IO;
    }
    o->capacity = (uint32_t)trailer, o->erase_size = (uint32_t)first.fs_size;
    o->write_unit =
        flash_area_align(z->area) < 16u ? 16u : (uint32_t)flash_area_align(z->area);
    o->slot = (uint8_t)(1u - z->running_slot);
    o->capabilities = 0u; /* no resume: flash_img_init_id starts at 0 */
    return TPP_UPDATES_OK;
}

/** Slot begin: starts a buffered write of the other slot from its start; a resumed write
 * is not supported. @param u the adaptor (a tpp_updates_zephyr) @param size not used
 * @param resume_at must be 0 @return OK, INVALID_ARGUMENT or IO */
static int32_t s_begin(void *u, uint32_t size, uint32_t resume_at) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    (void)size;
    if (resume_at != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    z->open = 0u;
    if (flash_img_init_id(&z->img, tpp_zephyr_area_id((uint8_t)(1u - z->running_slot))) !=
        0) {
        return TPP_UPDATES_E_IO;
    }
    z->open = 1u, z->written = 0u;
    return TPP_UPDATES_OK;
}

/** Slot write: appends len bytes at offset, which must be where the last write ended.
 * @param u the adaptor (a tpp_updates_zephyr) @param offset the offset @param data the
 * bytes @param len how many @return OK, INVALID_ARGUMENT or IO */
static int32_t s_write(void *u, uint32_t offset, const uint8_t *data, uint32_t len) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    if (!z->open || offset != z->written) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (flash_img_buffered_write(&z->img, data, len, false) != 0) {
        return TPP_UPDATES_E_IO;
    }
    z->written += len;
    return TPP_UPDATES_OK;
}

/** Slot sync: the bytes flash_img has written out, never more than were given (it is not
 * flushed, which would pad it). @param u the adaptor (a tpp_updates_zephyr)
 * @param durable the bytes @return OK */
static int32_t s_sync(void *u, uint32_t *durable) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    *durable =
        z->open
            ? (uint32_t)flash_img_bytes_written(&z->img)
            : 0u; /* never flushes: flash_img.h says a flush pads to the buffer size */
    if (*durable > z->written) {
        *durable = z->written;
    }
    return TPP_UPDATES_OK;
}

/** Slot tag: 0, because Zephyr gives no image hash without mcumgr; the core uses the
 * version instead. @param u not used @param tag set to 0 @return OK */
static int32_t s_tag(void *u, uint32_t *tag) {
    (void)u;
    *tag = 0u; /* none: img_mgmt_read_info would give the hash but needs the mcumgr image
                  group; the core falls back to the version */
    return TPP_UPDATES_OK;
}

/** Slot read: len bytes of the slot at offset; Corrupt when the flash cannot be read.
 * @param u the adaptor (a tpp_updates_zephyr) @param offset the offset @param out where
 * the bytes go @param len how many @return OK, or CORRUPT */
static int32_t s_read(void *u, uint32_t offset, uint8_t *out, uint32_t len) {
    const tpp_updates_zephyr *z = (const tpp_updates_zephyr *)u;
    return flash_area_read(z->area, (off_t)offset, out, len) == 0 ? TPP_UPDATES_OK
                                                                  : TPP_UPDATES_E_CORRUPT;
}

/** Slot finish: flushes the last partial block; MCUboot checks the signature at the next
 * boot. @param u the adaptor (a tpp_updates_zephyr) @return OK, BAD_STATE when no write
 * is open, or IO */
static int32_t s_finish(void *u) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    if (!z->open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    z->open = 0u;
    /* The flush writes the last partial block. MCUboot checks the image signature at the
     * next boot, not here: a bad image is a failed trial, never REJECTED. */
    return flash_img_buffered_write(&z->img, NULL, 0u, true) == 0 ? TPP_UPDATES_OK
                                                                  : TPP_UPDATES_E_IO;
}

/** Slot erase: erases the other slot. @param u the adaptor (a tpp_updates_zephyr) @return
 * OK, or IO */
static int32_t s_erase(void *u) {
    tpp_updates_zephyr *z = (tpp_updates_zephyr *)u;
    z->open = 0u, z->written = 0u;
    return boot_erase_img_bank(tpp_zephyr_area_id((uint8_t)(1u - z->running_slot))) == 0
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_IO;
}

void tpp_updates_zephyr_slot(tpp_updates_zephyr *z, tpp_updates_slot_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->user = z;
    out->info = s_info, out->begin = s_begin, out->write = s_write, out->sync = s_sync,
    out->image_tag = s_tag;
    out->read = s_read, out->finish = s_finish, out->erase = s_erase;
}
