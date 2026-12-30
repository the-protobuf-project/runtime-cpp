// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/esp-idf/boot.c
 * The boot table over esp_ota_*. NOT RUN (see tpp_updates_esp.h). Trial boot is reported
 * only when TPP_UPDATES_ESP_TRIAL is 1, which follows
 * CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE of the application's sdkconfig unless the build
 * sets it.
 * @ingroup updates_adaptors */
#include <string.h>

#include "esp_app_desc.h"
#include "esp_flash_partitions.h"
#include "esp_map.h"
#include "esp_system.h"
#include "tpp_updates_esp.h"

#ifndef TPP_UPDATES_ESP_TRIAL
/** 1 when the boot table reports a trial boot: by default the
 * CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE of the sdkconfig of the application. */
#ifdef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#define TPP_UPDATES_ESP_TRIAL 1
#else
#define TPP_UPDATES_ESP_TRIAL 0
#endif
#endif

/** "major.minor.revision" or "major.minor.revision.build" to the 8 bytes of platform.h.
 * @param s the text @param out the 8 bytes @return 1, or 0 when the text is not that */
static int parse_version(const char *s, uint8_t out[8]) {
    uint32_t v[4] = {0u, 0u, 0u, 0u};
    uint32_t n = 0u, digits = 0u;
    for (; *s != '\0'; s++) {
        if (*s >= '0' && *s <= '9' && v[n] < 100000u) {
            v[n] = v[n] * 10u + (uint32_t)(*s - '0'), digits++;
        } else if (*s == '.' && digits != 0u && n < 3u) {
            n++, digits = 0u;
        } else {
            return 0;
        }
    }
    if (n < 2u || digits == 0u || v[0] > 255u || v[1] > 255u || v[2] > 65535u) {
        return 0;
    }
    out[0] = (uint8_t)v[0], out[1] = (uint8_t)v[1], out[2] = (uint8_t)(v[2] & 0xFFu),
    out[3] = (uint8_t)(v[2] >> 8);
    for (uint32_t i = 0u; i < 4u; i++) {
        out[4u + i] = (uint8_t)(v[3] >> (8u * i));
    }
    return 1;
}

/** The reset reason of the updates core for an ESP-IDF reset reason. @param r the
 * esp_reset_reason_t @return a tpp_updates_reset */
static uint8_t reason(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON:
            return TPP_UPDATES_RESET_POWER_ON;
        case ESP_RST_SW:
            return TPP_UPDATES_RESET_SOFTWARE;
        case ESP_RST_PANIC:
            return TPP_UPDATES_RESET_PANIC;
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
            return TPP_UPDATES_RESET_WATCHDOG;
        case ESP_RST_BROWNOUT:
            return TPP_UPDATES_RESET_BROWNOUT;
        case ESP_RST_DEEPSLEEP:
            return TPP_UPDATES_RESET_DEEP_SLEEP;
        case ESP_RST_EXT:
        case ESP_RST_USB:
        case ESP_RST_JTAG:
            return TPP_UPDATES_RESET_EXTERNAL;
        default:
            return TPP_UPDATES_RESET_UNKNOWN;
    }
}

/** The OTA number of an app partition (ota_0 is 0). @param p the partition @return its
 * number */
static uint8_t index_of(const esp_partition_t *p) {
    return (uint8_t)(p->subtype - ESP_PARTITION_SUBTYPE_APP_OTA_MIN);
}

/** Boot info: the running and the target slot, the trial state, and the version and tag
 * of the running image; Unsupported when running from the factory slot. @param u the
 * adaptor (a tpp_updates_esp) @param o the info to fill @return OK, or UNSUPPORTED */
static int32_t b_info(void *u, tpp_updates_boot_info *o) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    const esp_partition_t *run = esp_ota_get_running_partition(),
                          *boot = esp_ota_get_boot_partition();
    esp_ota_img_states_t st = ESP_OTA_IMG_UNDEFINED;
    esp_app_desc_t desc;
    uint8_t sha[32];
    if (run == NULL || e->target == NULL ||
        run->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN) {
        return TPP_UPDATES_E_UNSUPPORTED; /* running from the factory slot: no pair */
    }
    o->running_slot = index_of(run), o->target_slot = index_of(e->target);
    o->trial = TPP_UPDATES_TRIAL_NONE, o->confirmed = 1u;
    if (esp_ota_get_state_partition(run, &st) == ESP_OK &&
        st == ESP_OTA_IMG_PENDING_VERIFY) {
        o->trial = TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED, o->confirmed = 0u;
    } else if (boot != NULL && boot != run &&
               esp_ota_get_state_partition(boot, &st) == ESP_OK &&
               st == ESP_OTA_IMG_NEW) {
        o->trial = TPP_UPDATES_TRIAL_PENDING;
    } else if (esp_ota_get_last_invalid_partition() == e->target) {
        o->trial = TPP_UPDATES_TRIAL_REVERTED;
    }
    memset(o->running_version, 0, sizeof o->running_version);
    o->capabilities = 0u;
    if (esp_ota_get_partition_description(run, &desc) == ESP_OK &&
        parse_version(desc.version, o->running_version) && TPP_UPDATES_ESP_TRIAL) {
        o->capabilities = TPP_UPDATES_CAP_TRIAL |
                          TPP_UPDATES_CAP_ROLLBACK; /* a version that does not parse: no
                                                       trial, so no update is taken */
    }
    o->reset_reason = reason(esp_reset_reason());
    o->running_image_tag = 0u;
    if (esp_partition_get_sha256(run, sha) == ESP_OK) {
        o->running_image_tag = (uint32_t)sha[0] | (uint32_t)sha[1] << 8 |
                               (uint32_t)sha[2] << 16 | (uint32_t)sha[3] << 24;
    }
    return TPP_UPDATES_OK;
}

/** Boot mark: makes the target slot boot next as a trial; BadState while the running
 * image itself is still on trial. @param u the adaptor (a tpp_updates_esp) @param slot
 * the OTA number of the target @return OK, UNSUPPORTED, INVALID_ARGUMENT, BAD_STATE, or
 * the result of esp_ota_set_boot_partition */
static int32_t b_mark(void *u, uint8_t slot) {
    const tpp_updates_esp *e = (const tpp_updates_esp *)u;
    esp_ota_img_states_t st;
    if (!TPP_UPDATES_ESP_TRIAL) {
        return TPP_UPDATES_E_UNSUPPORTED;
    }
    if (slot != index_of(e->target)) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
        st == ESP_OTA_IMG_PENDING_VERIFY) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    return tpp_updates_esp_map(esp_ota_set_boot_partition(
        e->target)); /* verifies the image, then writes otadata; the bootloader makes it
                        PENDING_VERIFY */
}

/** Boot confirm: keeps the running image and cancels the rollback. @param u the adaptor
 * (a tpp_updates_esp) @return OK, or the result of the call as a result of the core */
static int32_t b_confirm(void *u) {
    (void)u;
    return tpp_updates_esp_map(esp_ota_mark_app_valid_cancel_rollback());
}

/** Boot rollback: marks the running image invalid, so the next boot goes back to the
 * other slot; it does not restart. @param u the adaptor (a tpp_updates_esp) @return OK,
 * or the result of the call as a result of the core */
static int32_t b_rollback(void *u) {
    (void)u;
    return tpp_updates_esp_map(esp_ota_mark_app_invalid_rollback());
} /* no restart */

/** Boot cancel: boots the running image again, which takes the pending trial back.
 * @param u the adaptor (a tpp_updates_esp) @return OK, or the result of the call as a
 * result of the core */
static int32_t b_cancel(void *u) {
    (void)u;
    return tpp_updates_esp_map(esp_ota_set_boot_partition(
        esp_ota_get_running_partition())); /* my reading of the call: not run, to be shown
                                              on a bench */
}

/** Boot reboot: restarts the chip; it never returns. @param u the adaptor (a
 * tpp_updates_esp) @return IO, which is never seen */
static int32_t b_reboot(void *u) {
    (void)u;
    esp_restart();
    return TPP_UPDATES_E_IO; /* esp_restart does not return */
}

void tpp_updates_esp_boot(tpp_updates_esp *e, tpp_updates_boot_ops *out) {
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out, out->abi_version = TPP_UPDATES_ABI_VERSION,
    out->user = e;
    out->info = b_info, out->mark_trial = b_mark, out->confirm = b_confirm,
    out->request_rollback = b_rollback, out->cancel_trial = b_cancel,
    out->reboot = b_reboot;
}
