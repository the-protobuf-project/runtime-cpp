/* ApplyUpdate (states.md rows 9 to 11), CancelUpdate (row 8), and the restart that follows an apply or a rollback. */
#include <string.h>

#include "internal.h"

void u_reboot(tpp_updates *u) {
    u->cfg.hooks->before_reboot(u->cfg.hooks->user);
    if (u->cfg.boot->reboot(u->cfg.boot->user) != TPP_UPDATES_OK) { /* the platform cannot restart now: try again in a second */
        u->reboot_wait = 1u;
        u->reboot_at_ms = u_now(u) + 1000u;
    }
}

int32_t tpp_updates_cancel(tpp_updates *u, uint32_t attempt_id) {
    if (u == NULL || !u->started) return TPP_UPDATES_E_INVALID_ARGUMENT;
    if (!u->have_rec || u->rec.state < TPP_UPDATES_STATE_OFFERED || u->rec.state > TPP_UPDATES_STATE_READY) return TPP_UPDATES_E_BAD_STATE; /* none, or from SWITCHING on */
    if (u->rec.attempt_id != attempt_id) return TPP_UPDATES_E_INVALID_ARGUMENT;
    return u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_CANCELLED, 0u);
}

static int32_t fail(tpp_updates *u, uint32_t reason, tpp_updates_reply *out) {
    const int32_t rc = u_end(u, TPP_UPDATES_STATE_FAILED, reason, 0u);
    memset(out, 0, sizeof *out);
    out->decision = TPP_UPDATES_DECISION_REFUSED, out->reason = reason, out->state = u->rec.state;
    return rc;
}

int32_t tpp_updates_apply(tpp_updates *u, uint32_t attempt_id, uint32_t reboot_delay_ms, tpp_updates_reply *out) {
    uint32_t retry = 0u, gate, r;
    int32_t rc;
    if (u == NULL || out == NULL || !u->started) return TPP_UPDATES_E_INVALID_ARGUMENT;
    if (!u->have_rec || (u->rec.state != TPP_UPDATES_STATE_READY && u->rec.state != TPP_UPDATES_STATE_SWITCHING)) return TPP_UPDATES_E_BAD_STATE;
    if (u->rec.attempt_id != attempt_id) return TPP_UPDATES_E_INVALID_ARGUMENT;
    memset(out, 0, sizeof *out);
    out->state = u->rec.state, out->offset = u->rec.offset, out->chunk_size = u->chunk;
    if (u->rec.state == TPP_UPDATES_STATE_SWITCHING) { /* a repeat is answered, nothing changes */
        out->decision = TPP_UPDATES_DECISION_ALREADY_ACCEPTED;
        return TPP_UPDATES_OK;
    }
    gate = (uint32_t)u->cfg.hooks->precheck(u->cfg.hooks->user, &retry);
    if (gate != TPP_UPDATES_GATE_OK) {
        out->decision = TPP_UPDATES_DECISION_REFUSED, out->reason = gate == TPP_UPDATES_GATE_BUSY ? TPP_UPDATES_REASON_BUSY : TPP_UPDATES_REASON_BATTERY_LOW, out->retry_after_s = retry;
        return TPP_UPDATES_OK;
    }
    /* The check of journal.md section 5, in this call: the manifest of the store, its signature, the slot read back (it holds the loop for the length of one read of the image). */
    if (u_load_manifest(u, attempt_id) != TPP_UPDATES_OK) return fail(u, TPP_UPDATES_REASON_STORE_ERROR, out);
    if ((r = u_recheck_signature(u)) != TPP_UPDATES_REASON_NONE) return fail(u, r, out);
    while ((r = u_verify_step(u)) == 0u) {}
    if (r != 1u) return fail(u, r == 2u ? TPP_UPDATES_REASON_DIGEST_MISMATCH : TPP_UPDATES_REASON_SLOT_ERROR, out);
    if ((rc = u_put(u, TPP_UPDATES_STATE_SWITCHING, 0u, u->rec.offset, 0u)) != TPP_UPDATES_OK) return rc; /* nothing is announced: the apply can be repeated */
    if (u->cfg.boot->mark_trial(u->cfg.boot->user, u->rec.slot) != TPP_UPDATES_OK) {
        rc = fail(u, TPP_UPDATES_REASON_BOOT_ERROR, out);
        u->cfg.boot->cancel_trial(u->cfg.boot->user); /* a failed mark may have left a part of itself (row 11) */
        return rc;
    }
    u->reboot_wait = 1u;
    u->reboot_at_ms = u_now(u) + (reboot_delay_ms != 0u ? reboot_delay_ms : U_DEFAULT_REBOOT_MS);
    out->decision = TPP_UPDATES_DECISION_ACCEPTED, out->state = u->rec.state;
    return TPP_UPDATES_OK;
}
