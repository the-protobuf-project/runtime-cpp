// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/step.c One step of the application loop; see conn.h. The
 * hooks, the wait and the wake are in hooks.c. @ingroup link_conn */
#include <stddef.h>

#include "link/drivers/conn/conn.h"

#define MAX_ROUNDS 16u /**< events handled by one step, each followed by one pump */
#define RETRY_MS                                                                    \
    100u /**< when to come back after a nonce source that has no value (events hook \
            only) */

/** The nonce of a new attempt: INVALID_ARGUMENT when the conn has no source, IO when the
 * source has no value (then *nonce is 0). @param conn the conn @param nonce receives the
 * nonce @return TPP_LINK_OK, or an error code as above */
static int32_t nonce_of(const tpp_link_conn *conn, uint32_t *nonce) {
    *nonce = 0u;
    if (conn->nonce == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* a driver left the source out: nothing is
                                               started, nothing is made up */
    }
    *nonce = conn->nonce(conn->nonce_user);
    return *nonce == 0u
               ? TPP_LINK_E_IO
               : TPP_LINK_OK; /* the source had no value: the next step asks again */
}

/** Keeps the first error. @param first the first error so far, TPP_LINK_OK for none
 * @param rc the code of the last call */
static void note(int32_t *first, int32_t rc) {
    if (rc < 0 && *first == TPP_LINK_OK) {
        *first = rc;
    }
}

/** UP: the nonce, then the unit size, then the handshake. A nonce that cannot be had
 * keeps the event for the next step. @param conn the conn @param unit the unit size of
 * the UP @param now_ms the time now, in ms @return TPP_LINK_OK, or the first error */
static int32_t go_up(tpp_link_conn *conn, uint32_t unit, uint64_t now_ms) {
    uint32_t nonce = 0u;
    const int32_t rc = nonce_of(conn, &nonce);
    if (rc != TPP_LINK_OK) {
        conn->pending_unit = unit;
        return rc;
    }
    conn->pending_unit = 0u;
    const int32_t set = tpp_link_set_mtu(conn->link, unit, now_ms);
    return set != TPP_LINK_OK ? set : tpp_link_transport_up(conn->link, nonce, now_ms);
}

/** Applies one event to the link. @param conn the conn @param ev the event @param now_ms
 * the time now, in ms @return TPP_LINK_OK, or the link's error; INVALID_ARGUMENT for an
 * unknown event */
static int32_t apply(tpp_link_conn *conn, const tpp_link_conn_event *ev,
                     uint64_t now_ms) {
    switch (ev->kind) {
        case TPP_LINK_CONN_UP:
            return ev->unit == 0u ? TPP_LINK_E_INVALID_ARGUMENT
                                  : go_up(conn, ev->unit, now_ms);
        case TPP_LINK_CONN_DOWN:
            return tpp_link_transport_down(conn->link, now_ms);
        case TPP_LINK_CONN_UNIT:
            return tpp_link_set_mtu(conn->link, ev->unit, now_ms);
        default:
            return TPP_LINK_E_INVALID_ARGUMENT;
    }
}

/** The next event: an UP that waited for its nonce first, then the hook's. 1 and *ev, 0
 * for none now, or a negative error of the hook. @param conn the conn @param ev receives
 * the event @return 1, 0 or a negative error */
static int32_t next_event(tpp_link_conn *conn, tpp_link_conn_event *ev) {
    if (conn->pending_unit != 0u) {
        ev->kind = TPP_LINK_CONN_UP;
        ev->unit = conn->pending_unit;
        return 1;
    }
    ev->kind = 0u;
    ev->unit = 0u;
    return conn->hooks->events(conn->slot.bytes, ev);
}

/** Without an events hook: the first step starts the handshake, as every driver did
 * before the hooks. @param conn the conn @param now_ms the time now, in ms @param next_ms
 * receives when to step again, or NULL @return TPP_LINK_OK, or the first error */
static int32_t step_up(tpp_link_conn *conn, uint64_t now_ms, uint64_t *next_ms) {
    int32_t first = TPP_LINK_OK;
    if (conn->started == 0u) {
        uint32_t nonce = 0u;
        const int32_t rc = nonce_of(conn, &nonce);
        if (rc != TPP_LINK_OK) {
            return rc;
        }
        conn->started = 1u;
        first = tpp_link_transport_up(conn->link, nonce, now_ms);
    }
    const int32_t rc = tpp_host_pump_step(&conn->pump, now_ms);
    note(&first, rc);
    if (next_ms != NULL) {
        *next_ms = tpp_host_pump_held(&conn->pump) != 0u
                       ? now_ms + 1u
                       : tpp_link_next_deadline(conn->link);
    }
    return first;
}

/**
 * With an events hook, as api.md section 7.1 orders it: the events that are there first,
 * then the pump (receive, tick, send), then events again; each further event starts
 * another round, at most MAX_ROUNDS per step. A pump is the last call of a step: an
 * events call that gave no event is followed by one more pump, and only then does the
 * step return, because an events hook may have read its port (the MQTT hook reads the
 * socket, the CAN hook the bus) and put a unit in its hand-over, which only a pump gives
 * to the link and acknowledges. A driver that keeps events and units in one queue gives
 * no event while a unit is first in line, and the pump then receives it: a unit queued
 * before an event is received before it.
 * @param conn the conn @param now_ms the time now, in ms @param next_ms receives when to
 * step again, or NULL @return TPP_LINK_OK, or the first error
 */
static int32_t step_events(tpp_link_conn *conn, uint64_t now_ms, uint64_t *next_ms) {
    int32_t first = TPP_LINK_OK;
    uint32_t rounds = 0u;
    int limit = 0;
    for (;;) {
        tpp_link_conn_event ev;
        const int32_t have = next_event(conn, &ev);
        note(&first, have); /* the hook failed: no event, and the pump still runs once */
        const int last =
            have <= 0 && rounds > 0u; /* the pump has run since the last event and none is
                                         left: this pump is the last call */
        if (have > 0) {
            const int32_t rc = apply(conn, &ev, now_ms);
            if (conn->pending_unit !=
                0u) { /* an UP without a nonce: the link is not touched and the UP stays
                         for the next step */
                if (next_ms != NULL) {
                    *next_ms = now_ms + RETRY_MS;
                }
                return rc;
            }
            note(&first, rc);
        }
        note(&first, tpp_host_pump_step(&conn->pump, now_ms));
        if (last != 0) {
            break; /* what the last events call read is given to the link now */
        }
        rounds++;
        if (rounds >= MAX_ROUNDS) {
            limit = 1; /* another event may wait: come back at once */
            break;
        }
    }
    if (next_ms != NULL) {
        *next_ms = limit != 0 ? now_ms : tpp_link_next_deadline(conn->link);
        if (limit == 0 && tpp_host_pump_held(&conn->pump) != 0u) {
            *next_ms = now_ms + 1u;
        }
    }
    return first;
}

int32_t tpp_link_conn_step(tpp_link_conn *conn, uint64_t now_ms, uint64_t *next_ms) {
    if (conn == NULL || conn->link == NULL || conn->pump.ops.send == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    conn->last_ms = now_ms;
    if (conn->hooks != NULL && conn->hooks->events != NULL) {
        return step_events(conn, now_ms, next_ms);
    }
    return step_up(conn, now_ms, next_ms);
}
