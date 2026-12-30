// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/esp-idf/slot.c
 * The slot table over esp_ota_*. NOT RUN (see tpp_updates_esp.h). A fresh begin is
 * esp_ota_begin with OTA_WITH_SEQUENTIAL_WRITES: nothing is erased, each write erases
 * ahead (esp_ota_ops.c, need_erase), so begin never holds Link's timers. A resume is
 * esp_ota_resume with the same mode: it only records the offset, and the erase ahead
 * covers everything from resume_at on, which is a multiple of the erase unit as the core
 * asks.
 * @ingroup updates_adaptors */
#include <string.h>

#include "esp_map.h"
#include "tpp_updates_esp.h"

/** Aborts the OTA write that is open, if any. @param e the adaptor */
static void drop(tpp_updates_esp *e) {
    if (e->open) {
        (void)esp_ota_abort(e->handle);
    }
    e->open = 0u;
}

/** Slot info: the size and erase size of the target partition, writes of 16 bytes, its
 * OTA number, and that a write can be resumed. @param u the adaptor (a tpp_updates_esp)
 * @param o the info to fill @return OK */
static int32_t s_info(void *u, tpp_updates_slot_info *o) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    o->capacity = e->target->size, o->erase_size = e->target->erase_size,
    o->write_unit = 16u;
    o->slot = (uint8_t)(e->target->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN);
    o->capabilities = TPP_UPDATES_SLOT_CAP_RESUME;
    return TPP_UPDATES_OK;
}

/** Slot begin: starts an OTA write of size bytes, or resumes one at resume_at; aborts a
 * write that was open. @param u the adaptor (a tpp_updates_esp) @param size the size of
 * the image @param resume_at where to resume, 0 to start @return OK, INVALID_ARGUMENT, or
 * the result of the call */
static int32_t s_begin(void *u, uint32_t size, uint32_t resume_at) {
    tpp_updates_esp *e = (tpp_updates_esp *)u;
    esp_err_t err;
    if (size > e->target->size || resume_at > size) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    drop(e);
    err = resume_at == 0u
              ? esp_ota_begin(e->target, OTA_WITH_SEQUENTIAL_WRITES, &e->handle)
              : esp_ota_resume(e->target, OTA_WITH_SEQUENTIAL_WRITES, resume_at,
                               &e->handle);
    if (err != ESP_OK) {
        return tpp_updates_esp_map(err);
    }
    e->open = 1u, e->written = resume_at;
    return TPP_UPDATES_OK;
}

/** Slot write: appends len bytes at offset, which must be where the last write ended.
 * @param u the adaptor (a tpp_updates_esp) @param offset the offset @param data the bytes
 * @param len how many @return OK, INVALID_ARGUMENT, or the result of the call */
static int32_t s_write(void *u, uint32_t offset, const uint8_t *data, uint32_t len) {
    tpp_updates_esp *e = (tpp_updates_esp *)u;
    esp_err_t err;
    if (!e->open || offset != e->written) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    err = esp_ota_write(e->handle, data, len); /* the first write checks the image magic
                                                  byte: ESP_ERR_OTA_VALIDATE_FAILED */
    if (err != ESP_OK) {
        return tpp_updates_esp_map(err);
    }
    e->written += len;
    return TPP_UPDATES_OK;
}

/** Slot sync: the bytes that are surely in the flash, up to a multiple of 16 (esp_ota
 * holds the rest for flash encryption). @param u the adaptor (a tpp_updates_esp)
 * @param durable the bytes @return OK */
static int32_t s_sync(void *u, uint32_t *durable) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    *durable = e->written & ~15u; /* up to 15 bytes may be held for the encryption of the
                                     flash (partial_bytes in esp_ota_ops.c) */
    return TPP_UPDATES_OK;
}

/** Slot tag: the first four bytes of the partition's SHA-256, or 0 when it has none.
 * @param u the adaptor (a tpp_updates_esp) @param tag the tag @return OK */
static int32_t s_tag(void *u, uint32_t *tag) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    uint8_t sha[32];
    *tag = 0u;
    if (esp_partition_get_sha256(e->target, sha) != ESP_OK) {
        return TPP_UPDATES_OK; /* none: the core falls back to the version */
    }
    *tag = (uint32_t)sha[0] | (uint32_t)sha[1] << 8 | (uint32_t)sha[2] << 16 |
           (uint32_t)sha[3] << 24;
    return TPP_UPDATES_OK;
}

/** Slot read: len bytes of the partition at offset; Corrupt when the flash cannot be
 * read. @param u the adaptor (a tpp_updates_esp) @param offset the offset @param out
 * where the bytes go @param len how many @return OK, or CORRUPT */
static int32_t s_read(void *u, uint32_t offset, uint8_t *out, uint32_t len) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    return esp_partition_read(e->target, offset, out, len) == ESP_OK
               ? TPP_UPDATES_OK
               : TPP_UPDATES_E_CORRUPT;
}

/** Slot finish: ends the OTA write, which writes the held bytes and verifies the image
 * (and its signature when secure boot is on). @param u the adaptor (a tpp_updates_esp)
 * @return OK, BAD_STATE when no write is open, or the result of esp_ota_end */
static int32_t s_finish(void *u) {
    tpp_updates_esp *e = (tpp_updates_esp *)u;
    esp_err_t err;
    if (!e->open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    err = esp_ota_end(
        e->handle); /* writes the held bytes and checks the image (esp_image_verify, the
                       signature when secure boot is on) */
    e->open = 0u;   /* esp_ota_end frees the handle also when it fails */
    return tpp_updates_esp_map(err);
}

/** Slot erase: aborts an open write and erases the whole partition. @param u the adaptor
 * (a tpp_updates_esp) @return OK, or the result of the call as a result of the core */
static int32_t s_erase(void *u) {
    tpp_updates_esp *e = (tpp_updates_esp *)u;
    drop(e);
    e->written = 0u;
    return tpp_updates_esp_map(esp_partition_erase_range(e->target, 0u, e->target->size));
}

void tpp_updates_esp_slot(tpp_updates_esp *e, tpp_updates_slot_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->user = e;
    out->info = s_info, out->begin = s_begin, out->write = s_write, out->sync = s_sync,
    out->image_tag = s_tag;
    out->read = s_read, out->finish = s_finish, out->erase = s_erase;
}
