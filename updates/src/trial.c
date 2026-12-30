// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/src/trial.c The trial (states.md row 4, 12, 13 and section 5): the
 * health hook, the confirm, the timeout, the rollback and the calls of the updater that
 * belong to it. @ingroup updates_core */
#include <string.h>

#include "internal.h"

void u_trial_begin(tpp_updates *u) {
    const uint64_t now = u_now(u);
    u->trial_start_ms = now, u->next_health_ms = now, u->healthy_since_ms = 0u;
    u->healthy = u->host_ok = 0u;
    u->cfg.hooks->keep_awake(u->cfg.hooks->user, 1);
}

int32_t u_rollback(tpp_updates *u, uint32_t reason, uint32_t flags) {
    const int32_t rc =
        u_put(u, TPP_UPDATES_STATE_ROLLED_BACK, reason, u->rec.offset, flags);
    if (rc != TPP_UPDATES_OK) {
        return rc; /* still TRIAL: the next poll tries again */
    }
    u->cfg.hooks->keep_awake(u->cfg.hooks->user, 0);
    u->cfg.boot->request_rollback(
        u->cfg.boot->user); /* a failure does not stop the restart: the platform's own
                               rule decides */
    u->reboot_wait = 1u;
    u->reboot_at_ms = u_now(u);
    return TPP_UPDATES_OK;
}

/** True when the trial may be confirmed: healthy, and the host's word or long enough
 * healthy time, as the confirm mode says. @param u the core @param now the time in
 * milliseconds @return 1 when it may be confirmed, else 0 */
static int met(const tpp_updates *u, uint64_t now) {
    const int self = u->healthy && now - u->healthy_since_ms >= u->cfg.confirm.healthy_ms;
    switch (u->cfg.confirm.mode) {
        case TPP_UPDATES_CONFIRM_HOST:
            return u->healthy && u->host_ok;
        case TPP_UPDATES_CONFIRM_SELF:
            return self;
        default:
            return u->healthy && (u->host_ok || self);
    }
}

uint64_t u_trial_wake(const tpp_updates *u) {
    const uint64_t end = u->trial_start_ms + u->cfg.confirm.trial_timeout_ms;
    return u->next_health_ms < end ? u->next_health_ms : end;
}

int u_trial_step(tpp_updates *u) {
    const uint64_t now = u_now(u);
    if (now >= u->next_health_ms) {
        const int32_t h = u->cfg.hooks->health(u->cfg.hooks->user);
        u->next_health_ms = now + 1000u;
        if (h == TPP_UPDATES_HEALTH_FAILED) {
            return u_rollback(u, TPP_UPDATES_REASON_HEALTH_FAILED, 0u),
                   1; /* a failed health always wins */
        }
        if (h == TPP_UPDATES_HEALTH_OK) {
            if (!u->healthy) {
                u->healthy = 1u, u->healthy_since_ms = now;
            }
        } else {
            u->healthy = 0u;
        }
    }
    if (met(u, now) &&
        u->cfg.boot->confirm(u->cfg.boot->user) ==
            TPP_UPDATES_OK) { /* the platform first, then the record (section 5) */
        if (u_put(u, TPP_UPDATES_STATE_CONFIRMED, 0u, u->rec.offset, 0u) ==
            TPP_UPDATES_OK) {
            u->cfg.hooks->keep_awake(u->cfg.hooks->user, 0);
        }
        return 1;
    }
    if (now - u->trial_start_ms >= u->cfg.confirm.trial_timeout_ms) {
        return u_rollback(u, TPP_UPDATES_REASON_CONFIRM_TIMEOUT, 0u), 1;
    }
    return now >= u->next_health_ms;
}

int32_t tpp_updates_confirm_trial(tpp_updates *u, uint32_t attempt_id) {
    if (u == NULL || !u->started) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!u->have_rec || u->rec.attempt_id != attempt_id) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    if (u->rec.state == TPP_UPDATES_STATE_CONFIRMED) {
        return TPP_UPDATES_OK;
    }
    if (u->rec.state != TPP_UPDATES_STATE_TRIAL) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    u->host_ok = 1u;
    return TPP_UPDATES_OK;
}

int32_t tpp_updates_revert(tpp_updates *u, uint32_t attempt_id) {
    if (u == NULL || !u->started) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    if (!u->have_rec || u->rec.attempt_id != attempt_id ||
        u->rec.state != TPP_UPDATES_STATE_TRIAL) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    return u_rollback(u, TPP_UPDATES_REASON_HOST_ROLLBACK, 0u);
}
