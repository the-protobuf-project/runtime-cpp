// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/core.c The device core: configuration, memory, status, history, and
 * the poll that picks the next step (docs/updates/platform-app.md section 4).
 * @ingroup updates_core */
#include <string.h>

#include "internal.h"

/** Rounds n up to a multiple of 8. @param n the size @return n rounded up */
static uint32_t align8(uint32_t n) {
    return (n + 7u) & ~7u;
}

int32_t tpp_updates_memory_size(const tpp_updates_config *c) {
    if (c == NULL || c->struct_size < sizeof *c ||
        c->abi_version != TPP_UPDATES_ABI_VERSION) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (c->boot == NULL || c->slot == NULL || c->store == NULL || c->crypto == NULL ||
        c->clock == NULL || c->hooks == NULL) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (c->hw_rev >= 32u || c->staging_count < 1u || c->staging_count > 8u ||
        c->max_chunk < 16u || c->max_chunk > 240u || c->max_chunk % 16u != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (c->confirm.mode < 1u || c->confirm.mode > 3u || c->confirm.healthy_ms < 1000u ||
        c->confirm.healthy_ms > 3600000u ||
        c->confirm.trial_timeout_ms < c->confirm.healthy_ms) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (c->crypto->sha256_ctx_size(c->crypto->user) > TPP_UPDATES_SHA256_CTX_MAX) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    return (int32_t)(align8((uint32_t)sizeof(tpp_updates)) +
                     align8(c->staging_count * 4u) + align8(TPP_UPDATES_SHA256_CTX_MAX) +
                     align8(c->staging_count * c->max_chunk));
}

int32_t tpp_updates_init(void *memory, uint32_t memory_len, const tpp_updates_config *cfg,
                         tpp_updates **out) {
    const int32_t need = tpp_updates_memory_size(cfg);
    tpp_updates *u;
    uint8_t *p;
    if (need < 0) {
        return need;
    }
    if (memory == NULL || out == NULL || memory_len < (uint32_t)need ||
        ((uintptr_t)memory & (TPP_UPDATES_ALIGN - 1u)) != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(memory, 0, (uint32_t)need);
    u = (tpp_updates *)memory;
    u->cfg = *cfg;
    u->magic = U_MAGIC;
    p = (uint8_t *)memory + align8((uint32_t)sizeof *u);
    u->stage_len = (uint32_t *)(void *)p;
    p += align8(cfg->staging_count * 4u);
    u->ctx = p;
    p += align8(TPP_UPDATES_SHA256_CTX_MAX);
    u->stage = p;
    u->chunk = cfg->max_chunk;
    *out = u;
    return TPP_UPDATES_OK;
}

int32_t u_slot_info(const tpp_updates *u, tpp_updates_slot_info *si) {
    memset(si, 0, sizeof *si);
    si->struct_size = (uint32_t)sizeof *si, si->abi_version = TPP_UPDATES_ABI_VERSION;
    return u->cfg.slot->info(u->cfg.slot->user, si);
}

/** The bits of messages.md section 1 (DeviceInfo.capabilities) from the tables and the
 * settings. @param u the core (its crypto table and confirm mode) @param bi what the boot
 * table reports @param si what the slot reports @return the bits */
static uint32_t capabilities(const tpp_updates *u, const tpp_updates_boot_info *bi,
                             const tpp_updates_slot_info *si) {
    const uint32_t cm = u->cfg.confirm.mode;
    return ((si->capabilities & TPP_UPDATES_SLOT_CAP_RESUME) != 0u ? 1u : 0u) |
           ((bi->capabilities & TPP_UPDATES_CAP_TRIAL) != 0u ? 2u : 0u) |
           ((bi->capabilities & TPP_UPDATES_CAP_ROLLBACK) != 0u ? 4u : 0u) |
           ((u->cfg.crypto->sig_algs & (1u << TPP_UPDATES_SIG_ED25519)) != 0u ? 8u : 0u) |
           ((u->cfg.crypto->sig_algs & (1u << TPP_UPDATES_SIG_ECDSA_P256)) != 0u ? 16u
                                                                                 : 0u) |
           ((cm & TPP_UPDATES_CONFIRM_HOST) != 0u ? 32u : 0u) |
           ((cm & TPP_UPDATES_CONFIRM_SELF) != 0u ? 64u : 0u);
}

uint32_t tpp_updates_credit(const tpp_updates *u) {
    return u->cfg.staging_count - u->count;
}

int32_t tpp_updates_status_get(tpp_updates *u, tpp_updates_status *out) {
    tpp_updates_boot_info bi;
    tpp_updates_slot_info si;
    memset(out, 0, sizeof *out);
    out->struct_size = (uint32_t)sizeof *out;
    out->abi_version = TPP_UPDATES_ABI_VERSION;
    memset(&bi, 0, sizeof bi);
    bi.struct_size = (uint32_t)sizeof bi, bi.abi_version = TPP_UPDATES_ABI_VERSION;
    memset(&si, 0, sizeof si);
    if (u->cfg.boot->info(u->cfg.boot->user, &bi) == TPP_UPDATES_OK) {
        out->running = tpp_updates_version_read(bi.running_version);
        out->running_confirmed = bi.confirmed;
    }
    if (u_slot_info(u, &si) == TPP_UPDATES_OK) {
        out->slot_capacity = si.capacity, out->erase_size = si.erase_size;
    }
    out->capabilities = capabilities(u, &bi, &si);
    out->hw_rev = u->cfg.hw_rev;
    memcpy(out->product_id, u->cfg.product_id, 16);
    out->security_floor = u->floor;
    out->max_chunk = u->cfg.max_chunk;
    out->state = u->have_rec ? u->rec.state : (uint32_t)TPP_UPDATES_STATE_IDLE;
    out->reason = u->have_rec ? u->rec.reason : 0u;
    out->attempt_id = u->have_rec ? u->rec.attempt_id : 0u;
    out->offset = u->rec.state == TPP_UPDATES_STATE_DOWNLOADING ||
                          u->rec.state == TPP_UPDATES_STATE_OFFERED
                      ? u->live
                      : u->rec.offset;
    out->size = u->rec.size;
    out->to_version = u->rec.to_version;
    out->from_version = u->rec.from_version;
    out->security_version = u->rec.security_version;
    out->reset_reason = u->rec.state == TPP_UPDATES_STATE_ROLLED_BACK
                            ? u->rec.flags & TPP_UPDATES_FLAG_RESET_MASK
                            : 0u;
    out->staging_count = u->cfg.staging_count;
    memcpy(out->image_digest, u->rec.image_digest, 32);
    out->failures = u->failures;
    out->logs_damaged = u->damaged;
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_history_get(tpp_updates *u, uint32_t index, tpp_updates_record *out) {
    uint8_t cell[96];
    uint32_t seen = 0u;
    for (uint32_t i = 0u;
         u->cfg.store->log_read(u->cfg.store->user, TPP_UPDATES_LOG_HISTORY, i, cell) ==
         TPP_UPDATES_OK;
         i++) {
        if (tpp_updates_record_decode(cell, out) != TPP_UPDATES_CELL_VALID) {
            continue;
        }
        if (seen++ == index) {
            return TPP_UPDATES_OK;
        }
    }
    return TPP_UPDATES_E_NOT_FOUND;
}

uint64_t tpp_updates_poll(tpp_updates *u) {
    uint64_t now;
    if (u == NULL || u->magic != U_MAGIC || !u->started) {
        return UINT64_MAX;
    }
    now = u_now(u);
    if (u->reboot_wait) { /* the restart that apply or a rollback asked for */
        if (now < u->reboot_at_ms) {
            return u->reboot_at_ms;
        }
        u->reboot_wait = 0u;
        u_reboot(u);
        return UINT64_MAX;
    }
    if (u->rec.state == TPP_UPDATES_STATE_TRIAL) {
        return u_trial_step(u) ? 0u : u_trial_wake(u);
    }
    if (u_upload_step(u) || u_apply_step(u)) {
        return 0u;
    }
    if (u->rec.state == TPP_UPDATES_STATE_VERIFYING && u->phase == 2u) {
        const uint32_t r = u_verify_step(u);
        if (r == 0u) {
            return 0u;
        }
        if (r == 1u) {
            uint32_t tag = 0u;
            if (u->cfg.slot->image_tag(u->cfg.slot->user, &tag) != TPP_UPDATES_OK) {
                tag = 0u;
            }
            u->rec.image_tag[0] = (uint8_t)tag, u->rec.image_tag[1] = (uint8_t)(tag >> 8),
            u->rec.image_tag[2] = (uint8_t)(tag >> 16),
            u->rec.image_tag[3] = (uint8_t)(tag >> 24);
            if (u_put(u, TPP_UPDATES_STATE_READY, 0u, u->man.image_size, 0u) !=
                TPP_UPDATES_OK) {
                u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_STORE_ERROR, 0u);
            }
            u->phase = 0u;
        } else {
            u_end(u, TPP_UPDATES_STATE_FAILED,
                  r == 2u ? TPP_UPDATES_REASON_DIGEST_MISMATCH
                          : TPP_UPDATES_REASON_SLOT_ERROR,
                  0u);
        }
        return 0u;
    }
    return UINT64_MAX;
}
