// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/records.c The records of the core: the journal and the history are
 * appended here, the newest record of a log is read here (journal.md sections 2, 6 and
 * 7). @ingroup updates_core */
#include <string.h>

#include "internal.h"

uint64_t u_now(const tpp_updates *u) {
    return u->cfg.clock->now_ms(u->cfg.clock->user);
}

int u_active(const tpp_updates *u) {
    return u->have_rec && u->rec.state >= TPP_UPDATES_STATE_OFFERED &&
           u->rec.state <= TPP_UPDATES_STATE_TRIAL;
}

/** What read_cell needs to read the cells of one log. */
typedef struct reader {
    const tpp_updates_store_ops *store; /**< the store */
    uint32_t log;                       /**< the log, a tpp_updates_log */
} reader;

/** Reads cell index of the log that ctx names, for the record scan. @param ctx a reader
 * @param index the index of the cell @param cell where the 96 bytes go @return the
 * store's result */
static int32_t read_cell(void *ctx, uint32_t index, uint8_t cell[96]) {
    const reader *r = (const reader *)ctx;
    return r->store->log_read(r->store->user, r->log, index, cell);
}

int32_t u_newest(const tpp_updates *u, uint32_t log, tpp_updates_record *out) {
    reader r;
    uint32_t at = 0u;
    r.store = u->cfg.store;
    r.log = log;
    return tpp_updates_log_newest(read_cell, &r, 4096u, out, &at);
}

void u_new_attempt(tpp_updates *u, uint32_t attempt_id, uint32_t target_slot,
                   const tpp_updates_version *from) {
    tpp_updates_record *r = &u->rec;
    memset(r, 0, sizeof *r);
    r->seq = u->jseq;
    r->attempt_id = attempt_id;
    r->layout = TPP_UPDATES_RECORD_LAYOUT;
    r->slot = (uint8_t)target_slot;
    r->size = u->man.image_size;
    memcpy(r->image_digest, u->man.image_digest, 32);
    r->to_version = u->man.version;
    r->from_version = *from;
    r->security_version = u->man.security_version;
    r->security_floor = u->floor;
    u->have_rec = 1u;
}

/** Appends the record to the journal and, for an end state when hist is set, to the
 * history. @param u the core @param state the state @param reason the reason
 * @param offset the offset @param flags the flags @param hist append an end state to the
 * history too @return OK, or the store's error */
static int32_t put(tpp_updates *u, uint32_t state, uint32_t reason, uint32_t offset,
                   uint32_t flags, int hist) {
    tpp_updates_record r = u->rec;
    uint8_t cell[96];
    int32_t rc;
    r.seq = u->jseq + 1u;
    r.state = (uint8_t)state;
    r.reason = (uint8_t)reason;
    r.offset = offset;
    r.flags = flags;
    r.uptime_s = (uint32_t)(u_now(u) / 1000u);
    if (state == TPP_UPDATES_STATE_CONFIRMED && r.security_version > u->floor) {
        u->floor = r.security_version; /* the floor rises at CONFIRMED and never falls */
    }
    r.security_floor = u->floor;
    tpp_updates_record_encode(&r, cell);
    rc = u->cfg.store->log_append(u->cfg.store->user, TPP_UPDATES_LOG_JOURNAL, cell);
    if (rc != TPP_UPDATES_OK) {
        return rc;
    }
    u->rec = r;
    u->jseq = r.seq;
    u->have_rec = 1u;
    u->cfg.hooks->on_record(u->cfg.hooks->user, cell);
    if (hist &&
        state >= TPP_UPDATES_STATE_CONFIRMED) { /* an end state is appended to the history
                                                   too, which has its own seq */
        if (state != TPP_UPDATES_STATE_CONFIRMED) {
            u->failures++;
        }
        return u_hist_put(u, &r);
    }
    return TPP_UPDATES_OK;
}

int32_t u_put(tpp_updates *u, uint32_t state, uint32_t reason, uint32_t offset,
              uint32_t flags) {
    return put(u, state, reason, offset, flags, 1);
}

int32_t u_mark_tried(tpp_updates *u) {
    return put(u, u->rec.state, u->rec.reason, u->rec.offset,
               u->rec.flags | TPP_UPDATES_FLAG_RESTART_TRIED, 0);
}

int32_t u_hist_put(tpp_updates *u, const tpp_updates_record *rec) {
    tpp_updates_record r = *rec;
    uint8_t cell[96];
    const int32_t rc =
        (r.seq = u->hseq + 1u, tpp_updates_record_encode(&r, cell),
         u->cfg.store->log_append(u->cfg.store->user, TPP_UPDATES_LOG_HISTORY, cell));
    if (rc == TPP_UPDATES_OK) {
        u->hseq = r.seq;
    }
    return rc;
}

void u_release(tpp_updates *u) {
    if (u->slot_open) {
        u->cfg.slot->finish(
            u->cfg.slot->user); /* the interface has no abort: finish closes the begin and
                                   may refuse an incomplete image */
    }
    u->slot_open = u->staged = u->head = u->count = u->phase = u->ckpt = u->vpos =
        u->vstarted = u->applying = 0u; /* an ended attempt has no read-back that waits */
}

int32_t u_end(tpp_updates *u, uint32_t state, uint32_t reason, uint32_t flags) {
    const int32_t rc = u_put(u, state, reason, u->rec.offset, flags);
    u_release(u);
    if (rc !=
        TPP_UPDATES_OK) { /* the record could not be written: the state is still ended in
                             memory, and the next start finds the journal as it was */
        u->rec.state = (uint8_t)state;
        u->rec.reason = (uint8_t)reason;
    }
    return rc;
}
