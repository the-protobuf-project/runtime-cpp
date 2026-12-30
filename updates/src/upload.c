// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/upload.c The upload path: the opening of a call (states.md row 2),
   the staging of chunks (transfer.md sections 3 and 5) and the poll steps that write
   them, make the checkpoints (journal.md section 3) and end the image (rows 3, 4 and 7).
   @ingroup updates_core */
#include <string.h>

#include "internal.h"

/** Fills the reply of an upload: the decision, the reason, the state, the retry time, the
 * chunk size and the offset. @param u the core @param out the reply @param decision a
 * tpp_updates_decision @param reason a tpp_updates_reason @param retry the retry hint in
 * seconds */
static void reply_of(const tpp_updates *u, tpp_updates_reply *out, uint32_t decision,
                     uint32_t reason, uint32_t retry) {
    memset(out, 0, sizeof *out);
    out->decision = decision, out->reason = reason, out->state = u->rec.state,
    out->retry_after_s = retry;
    out->chunk_size = decision == TPP_UPDATES_DECISION_REFUSED ? 0u : u->chunk;
    out->offset = u->live + u->staged;
}

int32_t tpp_updates_upload_open(tpp_updates *u, uint32_t attempt_id,
                                tpp_updates_reply *out) {
    uint32_t retry = 0u, gate;
    int32_t rc;
    if (u == NULL || out == NULL || !u->started) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!u->have_rec || u->rec.attempt_id != attempt_id ||
        (u->rec.state != TPP_UPDATES_STATE_OFFERED &&
         u->rec.state != TPP_UPDATES_STATE_DOWNLOADING)) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (u->count != 0u) {
        return TPP_UPDATES_E_WOULD_BLOCK; /* chunks of an earlier call are still staged:
                                             the updater asks again (transfer.md section
                                             3) */
    }
    gate = (uint32_t)u->cfg.hooks->precheck(u->cfg.hooks->user, &retry);
    if (gate != TPP_UPDATES_GATE_OK) {
        reply_of(u, out, TPP_UPDATES_DECISION_REFUSED,
                 gate == TPP_UPDATES_GATE_BUSY ? TPP_UPDATES_REASON_BUSY
                                               : TPP_UPDATES_REASON_BATTERY_LOW,
                 retry);
        return TPP_UPDATES_OK;
    }
    rc = u->rec.state == TPP_UPDATES_STATE_OFFERED
             ? u_put(u, TPP_UPDATES_STATE_DOWNLOADING, 0u, 0u, 0u)
             : TPP_UPDATES_OK; /* row 2: the record, then the slot */
    if (rc != TPP_UPDATES_OK) {
        return rc;
    }
    if (!u->slot_open && u->phase == 0u) {
        rc = u->cfg.slot->begin(u->cfg.slot->user, u->rec.size, u->rec.offset);
        if (rc != TPP_UPDATES_OK) {
            u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_SLOT_ERROR, 0u);
            return rc;
        }
        u->slot_open = 1u;
        u->live = u->rec.offset;
        if (u->live == u->rec.size) {
            u->phase =
                1u; /* the checkpoint was at the end: only the end of the image is left */
        }
    }
    reply_of(u, out, TPP_UPDATES_DECISION_ACCEPTED, 0u, 0u);
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_upload(tpp_updates *u, uint32_t attempt_id, uint32_t offset,
                           const uint8_t *data, uint32_t len) {
    uint32_t stored, skip, n, at;
    if (u == NULL || data == NULL || len == 0u || !u->started) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    stored = u->live + u->staged;
    if (!u->have_rec || u->rec.attempt_id != attempt_id ||
        u->rec.state != TPP_UPDATES_STATE_DOWNLOADING || !u->slot_open) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (len > u->chunk || offset > stored ||
        len > u->rec.size - (offset < u->rec.size ? offset : u->rec.size)) {
        return TPP_UPDATES_E_INVALID_ARGUMENT; /* a gap, too long, or beyond the image */
    }
    if (offset + len != u->rec.size && len % 16u != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    skip = stored - offset;
    if (skip >= len) {
        return TPP_UPDATES_OK; /* all of it is there already */
    }
    if (u->count >= u->cfg.staging_count) {
        return TPP_UPDATES_E_WOULD_BLOCK;
    }
    n = len - skip;
    at = (u->head + u->count) % u->cfg.staging_count;
    memcpy(u->stage + (size_t)at * u->cfg.max_chunk, data + skip, n);
    u->stage_len[at] = n;
    u->count++;
    u->staged += n;
    return TPP_UPDATES_OK;
}

/** The checkpoint of row 3: sync, then the record at the last erase boundary that is
 * durable. @param u the core @return 1 (it did something) */
static int checkpoint(tpp_updates *u) {
    tpp_updates_slot_info si;
    uint32_t durable = 0u, at;
    u->ckpt = 0u;
    if (u_slot_info(u, &si) != TPP_UPDATES_OK ||
        u->cfg.slot->sync(u->cfg.slot->user, &durable) != TPP_UPDATES_OK) {
        return u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_SLOT_ERROR, 0u), 1;
    }
    if (durable > u->live) {
        durable = u->live;
    }
    at = durable / si.erase_size * si.erase_size;
    if (at > u->rec.offset &&
        u_put(u, TPP_UPDATES_STATE_DOWNLOADING, 0u, at, 0u) != TPP_UPDATES_OK) {
        u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_STORE_ERROR, 0u);
    }
    return 1;
}

/** Writes the oldest staged chunk to the slot, and sets a checkpoint when the write
 * crossed an erase boundary. @param u the core @return 1 (it did something) */
static int write_one(tpp_updates *u) {
    tpp_updates_slot_info si;
    const uint32_t n = u->stage_len[u->head];
    if (u->cfg.slot->write(u->cfg.slot->user, u->live,
                           u->stage + (size_t)u->head * u->cfg.max_chunk,
                           n) != TPP_UPDATES_OK) {
        return u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_SLOT_ERROR, 0u), 1;
    }
    if (u_slot_info(u, &si) == TPP_UPDATES_OK &&
        (si.capabilities & TPP_UPDATES_SLOT_CAP_RESUME) != 0u &&
        (u->live + n) / si.erase_size > u->live / si.erase_size) {
        u->ckpt =
            1u; /* crossed an erase boundary; a slot that cannot resume gets no
                   checkpoint, so every restart begins at 0 (journal.md section 3) */
    }
    u->live += n, u->staged -= n, u->head = (u->head + 1u) % u->cfg.staging_count,
                                  u->count--;
    if (u->live == u->rec.size) {
        u->phase = 1u;
    }
    return 1;
}

int u_upload_step(tpp_updates *u) {
    uint32_t durable = 0u;
    int32_t rc;
    if (u->rec.state != TPP_UPDATES_STATE_DOWNLOADING ||
        (!u->slot_open && u->phase != 4u)) {
        return 0;
    }
    if (u->phase == 1u) { /* the last byte is in: sync, finish, record VERIFYING (row 4),
                             one step at a time */
        if (u->cfg.slot->sync(u->cfg.slot->user, &durable) != TPP_UPDATES_OK) {
            return u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_SLOT_ERROR, 0u),
                   1;
        }
        u->phase = 3u;
        return 1;
    }
    if (u->phase == 3u) {
        u->slot_open = 0u;
        rc = u->cfg.slot->finish(u->cfg.slot->user);
        if (rc != TPP_UPDATES_OK) {
            return u_end(u, TPP_UPDATES_STATE_FAILED,
                         rc == TPP_UPDATES_E_REJECTED
                             ? TPP_UPDATES_REASON_PLATFORM_REJECTED
                             : TPP_UPDATES_REASON_SLOT_ERROR,
                         0u),
                   1;
        }
        u->phase = 4u;
        return 1;
    }
    if (u->phase == 4u) {
        if (u_put(u, TPP_UPDATES_STATE_VERIFYING, 0u, u->rec.size, 0u) !=
            TPP_UPDATES_OK) {
            return u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_STORE_ERROR, 0u),
                   1;
        }
        u->phase = 2u, u->vpos = u->vstarted = 0u;
        return 1;
    }
    if (u->ckpt) {
        return checkpoint(u);
    }
    return u->count != 0u ? write_one(u) : 0;
}
