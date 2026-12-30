// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/schedule/timers.c
 * Timers (spec.md section 6.5): which timer is due, in what order, and when the next one
 * is. Every module owns its timers and reports its earliest deadline; the loop here runs
 * the owner of the earliest due one (ties in the order of the table of section 6.5) and
 * settles a loss it asked for before the next one, because a timer whose owner was
 * cleared by an earlier one does not run.
 * @ingroup link_schedule */
#include "tpp/link/core/io/schedule/timers.h"

#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/data/channel/chan_tx_int.h"
#include "tpp/link/core/session/hello.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/io/receive/receive.h"
#include "tpp/link/core/io/receive/report.h"

/** The timer owners in the order of the table of spec.md section 6.5. */
enum {
    OWNER_SESSION, /**< the HELLO repeat and the setup timeout (hello.h) */
    OWNER_CHTX,    /**< the retransmission and BUSY timers of the channels */
    OWNER_CHRX,    /**< the reassembly timers */
    OWNER_CALLER,  /**< the deadlines of the issued calls */
    OWNER_CALLEE,  /**< the deadlines of the served calls */
    OWNER_N        /**< the number of owners */
};

/** Most timers run in one entry point; the rest is due again at the next one (a module
 * that does not move its deadline cannot hang the loop). */
enum {
    MAX_RUNS = 256 /**< the most timers run in one entry point */
};

/** The deadline of owner o; NOT_FOUND when it has none (a module that answers anything
 * but OK has none). @param l the link @param o the owner @param when receives the
 * deadline @return TPP_LINK_OK, or TPP_LINK_E_NOT_FOUND */
static int32_t deadline_of(const tpp_link *l, uint32_t o, uint32_t *when) {
    int32_t rc;
    switch (o) {
        case OWNER_SESSION:
            rc = tpp_link_session_deadline(l, when);
            break;
        case OWNER_CHTX:
            rc = tpp_link_chtx_deadline(l, when);
            break;
        case OWNER_CHRX:
            rc = tpp_link_chrx_deadline(l, when);
            break;
        case OWNER_CALLER:
            rc = tpp_link_caller_deadline(l, when);
            break;
        default:
            rc = tpp_link_callee_deadline(l, when);
            break;
    }
    return rc == TPP_LINK_OK ? TPP_LINK_OK : TPP_LINK_E_NOT_FOUND;
}

/** The earliest deadline of all owners and its owner (the first of equal ones in table
 * order); NOT_FOUND when none runs. @param l the link @param when receives the deadline
 * @param owner receives its owner @return TPP_LINK_OK, or TPP_LINK_E_NOT_FOUND */
static int32_t earliest(const tpp_link *l, uint32_t *when, uint32_t *owner) {
    int32_t found = TPP_LINK_E_NOT_FOUND;
    uint32_t o;
    for (o = 0u; o < (uint32_t)OWNER_N; o++) {
        uint32_t t = 0u;
        if (deadline_of(l, o, &t) == TPP_LINK_OK &&
            (found != TPP_LINK_OK || (uint32_t)(*when - t) - 1u < 0x7FFFFFFFu)) {
            *when = t; /* t is strictly before *when in wrapping time */
            *owner = o;
            found = TPP_LINK_OK;
        }
    }
    return found;
}

/** The retransmission or BUSY timer of every channel that is due; a message that ended is
 * reported to the message layer. @param l the link */
static void run_chtx(tpp_link *l) {
    uint32_t c;
    for (c = 0u; c < l->kept.channels; c++) {
        tpp_link_tx_done done;
        if (tpp_link_chtx_on_timer(l, c, &done) == TPP_LINK_OK) {
            (void)tpp_link_tx_report(l, &done);
        }
    }
}

/** Runs the timers of owner o that are due. @param l the link @param o the owner */
static void run_owner(tpp_link *l, uint32_t o) {
    switch (o) {
        case OWNER_SESSION:
            (void)tpp_link_session_expire(l);
            break;
        case OWNER_CHTX:
            run_chtx(l);
            break;
        case OWNER_CHRX:
            (void)tpp_link_chrx_expire(l);
            break;
        case OWNER_CALLER:
            (void)tpp_link_caller_expire(l);
            break;
        default:
            (void)tpp_link_callee_expire(l);
            break;
    }
}

int32_t tpp_link_timers_run(tpp_link *l) {
    uint32_t runs;
    for (runs = 0u; runs < (uint32_t)MAX_RUNS; runs++) {
        uint32_t when = 0u;
        uint32_t owner = 0u;
        if (earliest(l, &when, &owner) != TPP_LINK_OK ||
            !tpp_link_time_due(tpp_link_now(l), when)) {
            break;
        }
        run_owner(l, owner);
        (void)tpp_link_rx_settle(l);
    }
    return tpp_link_rx_settle(l);
}

int32_t tpp_link_timers_next(const tpp_link *l, uint32_t *when) {
    uint32_t owner = 0u;
    if (when == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return earliest(l, when, &owner);
}

int32_t tpp_link_timers_ack_policy(const tpp_link *l, uint32_t *timeout_ms,
                                   uint32_t *retries, uint32_t *cap_ms) {
    if (timeout_ms == NULL || retries == NULL || cap_ms == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_chtx_policy(
        l, timeout_ms, retries,
        cap_ms); /* the data layer owns the policy: it arms the timers */
}

int32_t tpp_link_timers_busy_delay(uint32_t sends, uint32_t *delay_ms) {
    if (delay_ms == NULL || sends < 1u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_chtx_busy_delay(sends, delay_ms);
}
