/* OfferUpdate (states.md row 1) and the facts that the checks of manifest.md section 3 need. */
#include <string.h>

#include "internal.h"

/* The last confirmed attempt: the newest CONFIRMED record of the history, or of the journal when the history holds none (manifest.md section 3). */
static void last_confirmed(tpp_updates *u, tpp_updates_offer_facts *f) {
    tpp_updates_record r;
    for (uint32_t i = 0u; tpp_updates_history_get(u, i, &r) == TPP_UPDATES_OK; i++) {
        if (r.state != TPP_UPDATES_STATE_CONFIRMED) continue;
        f->has_last = 1u, f->last_version = r.to_version;
        memcpy(f->last_digest, r.image_digest, 32);
        return;
    }
    if (u->have_rec && u->rec.state == TPP_UPDATES_STATE_CONFIRMED) f->has_last = 1u, f->last_version = u->rec.to_version, memcpy(f->last_digest, u->rec.image_digest, 32);
}

static int facts(tpp_updates *u, tpp_updates_offer_facts *f, tpp_updates_boot_info *bi, uint32_t *retry) {
    tpp_updates_slot_info si;
    memset(f, 0, sizeof *f);
    memset(bi, 0, sizeof *bi);
    bi->struct_size = (uint32_t)sizeof *bi, bi->abi_version = TPP_UPDATES_ABI_VERSION;
    si.struct_size = (uint32_t)sizeof si, si.abi_version = TPP_UPDATES_ABI_VERSION;
    if (u->cfg.boot->info(u->cfg.boot->user, bi) != TPP_UPDATES_OK || u->cfg.slot->info(u->cfg.slot->user, &si) != TPP_UPDATES_OK) return -1;
    f->struct_size = (uint32_t)sizeof *f, f->abi_version = TPP_UPDATES_ABI_VERSION;
    memcpy(f->product_id, u->cfg.product_id, 16);
    memcpy(f->audience_id, u->cfg.audience_id, 16);
    f->hw_rev = u->cfg.hw_rev, f->slot_capacity = si.capacity, f->security_floor = u->floor, f->failures = u->failures;
    f->running = tpp_updates_version_read(bi->running_version);
    f->trial_capable = (bi->capabilities & TPP_UPDATES_CAP_TRIAL) != 0u;
    f->attempt_active = (uint8_t)u_active(u);
    f->confirmed = bi->confirmed;
    f->gate = (uint8_t)u->cfg.hooks->precheck(u->cfg.hooks->user, retry);
    last_confirmed(u, f);
    return 0;
}

/* The same attempt and the same manifest as the latest attempt: the answer is the same as then plus the live state. */
static int same_offer(tpp_updates *u, uint32_t attempt_id, const uint8_t *body, uint32_t body_len, uint32_t key_id, const uint8_t *sig, uint32_t sig_len) {
    uint8_t keyb[4];
    if (!u_active(u) || u->rec.attempt_id != attempt_id || body_len != 108u || sig_len != 64u || u_load_manifest(u, attempt_id) != TPP_UPDATES_OK) return 0;
    for (int i = 0; i < 4; i++) keyb[i] = (uint8_t)(key_id >> (8 * i));
    return memcmp(u->blob + 4, body, 108) == 0 && memcmp(u->blob + 4 + 108, sig, 64) == 0 && memcmp(u->blob + 4 + 172, keyb, 4) == 0;
}

static void fill(const tpp_updates *u, tpp_updates_reply *out, uint32_t decision, uint32_t reason) {
    out->decision = decision, out->reason = reason, out->state = u->rec.state, out->chunk_size = decision == TPP_UPDATES_DECISION_REFUSED ? 0u : u->chunk;
    out->offset = u->rec.state == TPP_UPDATES_STATE_DOWNLOADING || u->rec.state == TPP_UPDATES_STATE_OFFERED ? u->live + u->staged : u->rec.offset;
}

int32_t tpp_updates_offer(tpp_updates *u, uint32_t attempt_id, const uint8_t *body, uint32_t body_len, uint32_t key_id, const uint8_t *sig, uint32_t sig_len,
                          uint32_t preferred_chunk, tpp_updates_reply *out) {
    tpp_updates_offer_facts f;
    tpp_updates_boot_info bi;
    tpp_updates_manifest m;
    uint32_t reason, retry = 0u;
    int32_t rc;
    if (u == NULL || out == NULL || !u->started || attempt_id == 0u || body == NULL || sig == NULL) return TPP_UPDATES_E_INVALID_ARGUMENT;
    if (preferred_chunk != 0u && (preferred_chunk < 16u || preferred_chunk > 240u || preferred_chunk % 16u != 0u)) return TPP_UPDATES_E_INVALID_ARGUMENT;
    memset(out, 0, sizeof *out);
    if (u->damaged) { /* the floor may have been lost with the log: no offer until the application says so */
        out->decision = TPP_UPDATES_DECISION_REFUSED, out->reason = TPP_UPDATES_REASON_STORE_ERROR, out->state = u->rec.state;
        return TPP_UPDATES_OK;
    }
    if (same_offer(u, attempt_id, body, body_len, key_id, sig, sig_len)) {
        fill(u, out, TPP_UPDATES_DECISION_ALREADY_ACCEPTED, 0u);
        out->chunk_size = u->chunk;
        return TPP_UPDATES_OK;
    }
    if (facts(u, &f, &bi, &retry) != 0) return TPP_UPDATES_E_IO;
    reason = tpp_updates_manifest_check(&f, u->cfg.crypto, body, body_len, key_id, sig, sig_len, &m);
    if (reason != TPP_UPDATES_REASON_NONE) {
        out->decision = TPP_UPDATES_DECISION_REFUSED, out->reason = reason, out->state = u->have_rec ? u->rec.state : (uint32_t)TPP_UPDATES_STATE_IDLE;
        out->current_attempt_id = reason == TPP_UPDATES_REASON_ATTEMPT_ACTIVE ? u->rec.attempt_id : 0u;
        out->retry_after_s = reason == TPP_UPDATES_REASON_BUSY || reason == TPP_UPDATES_REASON_BATTERY_LOW ? retry : 0u;
        return TPP_UPDATES_OK;
    }
    u->man = m;
    if ((rc = u_store_manifest(u, attempt_id, body, sig, key_id)) != TPP_UPDATES_OK) return rc;
    u_new_attempt(u, attempt_id, bi.target_slot, &f.running);
    u->chunk = preferred_chunk != 0u && preferred_chunk < u->cfg.max_chunk ? preferred_chunk : u->cfg.max_chunk;
    u->live = u->staged = u->head = u->count = u->phase = u->ckpt = u->vpos = u->vstarted = u->slot_open = 0u;
    if ((rc = u_put(u, TPP_UPDATES_STATE_OFFERED, 0u, 0u, 0u)) != TPP_UPDATES_OK) return rc;
    u_load_manifest(u, attempt_id); /* u->blob holds the manifest of the attempt for the repeats of the offer */
    fill(u, out, TPP_UPDATES_DECISION_ACCEPTED, 0u);
    return TPP_UPDATES_OK;
}
