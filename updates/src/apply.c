// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/apply.c ApplyUpdate (states.md rows 9 to 11), CancelUpdate (row 8),
 * and the restart that follows an apply or a rollback. @ingroup updates_core */
#include <string.h>

#include "internal.h"

void u_reboot(tpp_updates *u) {
    u->cfg.hooks->before_reboot(u->cfg.hooks->user);
    if (u->cfg.boot->reboot(u->cfg.boot->user) !=
        TPP_UPDATES_OK) { /* the platform cannot restart now: try again in a second */
        u->reboot_wait = 1u;
        u->reboot_at_ms = u_now(u) + 1000u;
    }
}

int32_t tpp_updates_cancel(tpp_updates *u, uint32_t attempt_id) {
    if (u == NULL || !u->started) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!u->have_rec || u->rec.state < TPP_UPDATES_STATE_OFFERED ||
        u->rec.state > TPP_UPDATES_STATE_READY) {
        return TPP_UPDATES_E_BAD_STATE; /* none, or from SWITCHING on */
    }
    if (u->rec.attempt_id != attempt_id) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    return u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_CANCELLED, 0u);
}

/** Ends the attempt as failed with reason and fills a refusal reply. @param u the core
 * @param reason why it failed @param out the reply to fill @return the result of ending
 * the attempt: OK, or the store's error */
static int32_t fail(tpp_updates *u, uint32_t reason, tpp_updates_reply *out) {
    const int32_t rc = u_end(u, TPP_UPDATES_STATE_FAILED, reason, 0u);
    memset(out, 0, sizeof *out);
    out->decision = TPP_UPDATES_DECISION_REFUSED, out->reason = reason,
    out->state = u->rec.state;
    return rc;
}

/** The states in which a repeat of apply is answered and changes nothing (service.md
 * section 5): the switch has begun or is over, for this attempt. @param state a
 * tpp_updates_state @return 1 for SWITCHING, TRIAL or CONFIRMED, else 0 */
static int answered(uint32_t state) {
    return state == TPP_UPDATES_STATE_SWITCHING || state == TPP_UPDATES_STATE_TRIAL ||
           state == TPP_UPDATES_STATE_CONFIRMED;
}

int32_t tpp_updates_apply(tpp_updates *u, uint32_t attempt_id, uint32_t reboot_delay_ms,
                          tpp_updates_reply *out) {
    uint32_t retry = 0u, gate, r;
    if (u == NULL || out == NULL || !u->started) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!u->have_rec ||
        (u->rec.state != TPP_UPDATES_STATE_READY && !answered(u->rec.state))) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (u->rec.attempt_id != attempt_id) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof *out);
    out->state = u->rec.state, out->offset = u->rec.offset, out->chunk_size = u->chunk;
    if (u->rec.state != TPP_UPDATES_STATE_READY ||
        u->applying) { /* a repeat: the read-back runs, or the switch has begun or is
                          over; nothing changes */
        out->decision = TPP_UPDATES_DECISION_ALREADY_ACCEPTED;
        return TPP_UPDATES_OK;
    }
    gate = (uint32_t)u->cfg.hooks->precheck(u->cfg.hooks->user, &retry);
    if (gate != TPP_UPDATES_GATE_OK) {
        out->decision = TPP_UPDATES_DECISION_REFUSED,
        out->reason = gate == TPP_UPDATES_GATE_BUSY ? TPP_UPDATES_REASON_BUSY
                                                    : TPP_UPDATES_REASON_BATTERY_LOW,
        out->retry_after_s = retry;
        return TPP_UPDATES_OK;
    }
    /* The checks of journal.md section 5 that run in this call: the manifest of the store
       and its signature (one signature check is the longest wait of a call). The
       read-back of the slot, the SWITCHING record and the mark follow in the polls
       (u_apply_step): a pass over the image inside a call would hold the loop past the
       retry budget of the REQUEST. */
    if (u_load_manifest(u, attempt_id) != TPP_UPDATES_OK) {
        return fail(u, TPP_UPDATES_REASON_STORE_ERROR, out);
    }
    r = u_recheck_signature(u);
    if (r != TPP_UPDATES_REASON_NONE) {
        return fail(u, r, out);
    }
    u->applying = 1u, u->apply_delay_ms = reboot_delay_ms, u->vpos = u->vstarted = 0u;
    out->decision = TPP_UPDATES_DECISION_ACCEPTED; /* the state stays READY: ACCEPTED does
                                                      not mean switched */
    return TPP_UPDATES_OK;
}

int u_apply_step(tpp_updates *u) {
    uint32_t r;
    if (!u->applying || u->rec.state != TPP_UPDATES_STATE_READY) {
        return 0;
    }
    r = u_verify_step(u);
    if (r == 0u) {
        return 1; /* one block read and hashed */
    }
    u->applying = 0u;
    if (r != 1u) { /* row 10: the slot differs from the manifest or cannot be read */
        (void)u_end(
            u, TPP_UPDATES_STATE_FAILED,
            r == 2u ? TPP_UPDATES_REASON_DIGEST_MISMATCH : TPP_UPDATES_REASON_SLOT_ERROR,
            0u);
        return 1;
    }
    if (u_put(u, TPP_UPDATES_STATE_SWITCHING, 0u, u->rec.offset, 0u) != TPP_UPDATES_OK) {
        return 1; /* nothing is announced: the state is READY and the apply can be
                     repeated */
    }
    if (u->cfg.boot->mark_trial(u->cfg.boot->user, u->rec.slot) !=
        TPP_UPDATES_OK) { /* row 11 */
        (void)u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_BOOT_ERROR, 0u);
        u->cfg.boot->cancel_trial(
            u->cfg.boot->user); /* a failed mark may have left a part of itself */
        return 1;
    }
    u->reboot_wait = 1u;
    u->reboot_at_ms =
        u_now(u) + (u->apply_delay_ms != 0u ? u->apply_delay_ms : U_DEFAULT_REBOOT_MS);
    return 1;
}
