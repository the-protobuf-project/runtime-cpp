// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/start.c What a start does (states.md section 4): read the two logs,
 * read what the platform says, and follow the first row of the restore table that
 * matches. @ingroup updates_core */
#include <string.h>

#include "internal.h"

int u_running_is_attempts(const tpp_updates *u, const tpp_updates_boot_info *bi) {
    const uint32_t tag =
        (uint32_t)u->rec.image_tag[0] | ((uint32_t)u->rec.image_tag[1] << 8) |
        ((uint32_t)u->rec.image_tag[2] << 16) | ((uint32_t)u->rec.image_tag[3] << 24);
    const tpp_updates_version run = tpp_updates_version_read(bi->running_version);
    if (bi->running_image_tag != 0u && tag != 0u) {
        return bi->running_image_tag == tag;
    }
    return tpp_updates_version_compare(&run, &u->rec.to_version) == 0;
}

/** The newest record of a log: the journal gives the attempt, the floor and the seq; the
 * history gives the floor and the seq. A damaged log is none (journal.md section 2).
 * @param u the core */
static void read_logs(tpp_updates *u) {
    tpp_updates_record r;
    uint32_t state, reason;
    int32_t rc = u_newest(u, TPP_UPDATES_LOG_JOURNAL, &r);
    if (rc == TPP_UPDATES_OK) {
        tpp_updates_record_effective(&r, &state, &reason);
        r.state = (uint8_t)state, r.reason = (uint8_t)reason;
        u->rec = r, u->have_rec = 1u, u->jseq = r.seq, u->floor = r.security_floor;
    } else if (rc == TPP_UPDATES_E_CORRUPT) {
        u->damaged |= 1u;
    }
    rc = u_newest(u, TPP_UPDATES_LOG_HISTORY, &r);
    if (rc == TPP_UPDATES_OK) {
        u->hseq = r.seq;
        if (r.security_floor > u->floor) {
            u->floor = r.security_floor;
        }
    } else if (rc == TPP_UPDATES_E_CORRUPT) {
        u->damaged |= 2u;
    }
}

/** An attempt that ended in the journal but not in the history is appended there again
 * (journal.md section 7), unless a log is damaged. @param u the core */
static void repair_history(tpp_updates *u) {
    tpp_updates_record h;
    if (u->damaged || !u->have_rec || u->rec.state < TPP_UPDATES_STATE_CONFIRMED) {
        return;
    }
    for (uint32_t i = 0u; tpp_updates_history_get(u, i, &h) == TPP_UPDATES_OK; i++) {
        if (h.attempt_id == u->rec.attempt_id) {
            return;
        }
    }
    if (u_hist_put(u, &u->rec) == TPP_UPDATES_OK) {
        u->counted++;
    }
}

/** Records that the attempt rolled back, with the reset reason of this start. @param u
 * the core @param reason why it rolled back @param bi the boot info (its reset reason
 * goes in the flags) */
static void to_rollback(tpp_updates *u, uint32_t reason,
                        const tpp_updates_boot_info *bi) {
    u_put(u, TPP_UPDATES_STATE_ROLLED_BACK, reason, u->rec.offset, bi->reset_reason);
}

/** Rows 9 to 12: an attempt before the switch keeps its manifest in RAM; one that does
 * not read back ends with STORE_ERROR. @param u the core */
static void resume_attempt(tpp_updates *u) {
    if (u_load_manifest(u, u->rec.attempt_id) != TPP_UPDATES_OK) {
        u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_STORE_ERROR, 0u);
        return;
    }
    u->chunk = u->cfg.max_chunk;
    u->live = u->rec.state == TPP_UPDATES_STATE_DOWNLOADING ? u->rec.offset : 0u;
    if (u->rec.state == TPP_UPDATES_STATE_VERIFYING) {
        u->phase = 2u;
    }
}

/** The rows with a switch in them (2 to 8, 13 to 15). @param u the core @param bi the
 * boot info of this start */
static void restore_switch(tpp_updates *u, const tpp_updates_boot_info *bi) {
    const uint32_t s = u->have_rec ? u->rec.state : 0u, t = bi->trial;
    const int ended = s == 0u || s >= TPP_UPDATES_STATE_CONFIRMED,
              unconf = t == TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED;
    const int mine = u->have_rec && u_running_is_attempts(u, bi);
    const int plain = t == TPP_UPDATES_TRIAL_NONE || t == TPP_UPDATES_TRIAL_REVERTED;
    if (s == TPP_UPDATES_STATE_SWITCHING &&
        t == TPP_UPDATES_TRIAL_PENDING) { /* row 2: one restart, never a loop */
        if ((u->rec.flags & TPP_UPDATES_FLAG_RESTART_TRIED) == 0u) {
            if (u_put(u, TPP_UPDATES_STATE_SWITCHING, 0u, u->rec.offset,
                      u->rec.flags | TPP_UPDATES_FLAG_RESTART_TRIED) == TPP_UPDATES_OK) {
                u->reboot_wait = 1u, u->reboot_at_ms = u_now(u);
            }
        } else if (u_end(u, TPP_UPDATES_STATE_FAILED, TPP_UPDATES_REASON_BOOT_ERROR,
                         0u) == TPP_UPDATES_OK) {
            u->cfg.boot->cancel_trial(u->cfg.boot->user);
        }
    } else if (s == TPP_UPDATES_STATE_SWITCHING && plain) { /* row 3 */
        to_rollback(u, TPP_UPDATES_REASON_NOT_SWITCHED, bi);
    } else if (s == TPP_UPDATES_STATE_SWITCHING && unconf && mine) { /* row 4 */
        if (u_put(u, TPP_UPDATES_STATE_TRIAL, 0u, u->rec.offset, 0u) == TPP_UPDATES_OK) {
            u_trial_begin(u);
        }
    } else if (s == TPP_UPDATES_STATE_SWITCHING && unconf) { /* row 5 */
        u_rollback(u, TPP_UPDATES_REASON_VERSION_MISMATCH, bi->reset_reason);
    } else if (s == TPP_UPDATES_STATE_TRIAL && plain && !mine) { /* row 6 */
        to_rollback(u, TPP_UPDATES_REASON_TRIAL_RESET, bi);
    } else if (s == TPP_UPDATES_STATE_TRIAL && t == TPP_UPDATES_TRIAL_NONE &&
               mine) { /* row 7: the confirm was made, the record was not */
        u_put(u, TPP_UPDATES_STATE_CONFIRMED, 0u, u->rec.offset, 0u);
    } else if (s == TPP_UPDATES_STATE_TRIAL &&
               unconf) { /* row 8: a restart of the core without a reset */
        u_trial_begin(u);
    } else if ((s == TPP_UPDATES_STATE_ROLLED_BACK || s == TPP_UPDATES_STATE_FAILED) &&
               unconf &&
               mine) { /* row 13: one restart, never a loop (the flag, as in row 2) */
        u->counted++;
        if ((u->rec.flags & TPP_UPDATES_FLAG_RESTART_TRIED) == 0u &&
            u_mark_tried(u) == TPP_UPDATES_OK) {
            u->cfg.boot->request_rollback(u->cfg.boot->user);
            u->reboot_wait = 1u, u->reboot_at_ms = u_now(u);
        } /* tried before and the image still runs on trial: the platform's own rule
             reverts it at the next reset; the application decides, as in row 15 */
    } else if ((ended || s == TPP_UPDATES_STATE_CONFIRMED) &&
               t == TPP_UPDATES_TRIAL_PENDING) { /* row 14 (none, CONFIRMED, ROLLED_BACK,
                                                    FAILED) */
        u->cfg.boot->cancel_trial(u->cfg.boot->user), u->counted++;
    } else if (ended &&
               unconf) { /* row 15: an unknown image, nothing is confirmed here */
        u->counted++;
    }
}

int32_t tpp_updates_start(tpp_updates *u) {
    tpp_updates_boot_info bi;
    if (u == NULL || u->magic != U_MAGIC) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(&bi, 0, sizeof bi);
    bi.struct_size = (uint32_t)sizeof bi, bi.abi_version = TPP_UPDATES_ABI_VERSION;
    if (u->cfg.boot->info(u->cfg.boot->user, &bi) != TPP_UPDATES_OK) {
        return TPP_UPDATES_E_IO;
    }
    u->started = 1u;
    read_logs(u);
    repair_history(u);
    if (u->have_rec && u->rec.state >= TPP_UPDATES_STATE_OFFERED &&
        u->rec.state <= TPP_UPDATES_STATE_READY) {
        resume_attempt(u);
    }
    restore_switch(u, &bi);
    u->failures = 0u;
    return TPP_UPDATES_OK;
}
