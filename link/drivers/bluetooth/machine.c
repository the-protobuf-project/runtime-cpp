// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/machine.c The records of a stack turned into events and
 * units; see binding.h and the rules of api.md section 7.1. Application task only.
 * @ingroup link_bluetooth */
#include <string.h>

#include "link/drivers/bluetooth/binding.h"
#include "link/drivers/shared/word.h"

/** Hand out event kind with the unit size next; at most one waits, and none is made while
 * one does. @param b the binding @param kind the event kind @param unit the unit size
 * that goes with it */
static void raise(tpp_bt_binding *b, uint32_t kind, uint32_t unit) {
    b->ev_kind = kind;
    b->ev_unit = unit;
}

/** The transport is down: the event, or nothing when Link was never told that it was up
 * (an UP that waits is taken back). @param b the binding */
static void down(tpp_bt_binding *b) {
    b->note = TPP_BT_NOTE_NONE;
    b->refused = 0u;
    if (b->ev_kind == TPP_LINK_CONN_UP) {
        b->ev_kind = 0u;
        b->up = 0u;
    } else if (b->up != 0u) {
        b->up = 0u;
        raise(b, TPP_LINK_CONN_DOWN, 0u);
    }
}

void tpp_bt_fail(tpp_bt_binding *b) {
    down(b);
    b->failed = 1u;
    if (b->owns != 0u && b->connected != 0u) {
        (void)tpp_bt_port_disconnect(
            b->port); /* an error means that it was over already */
    }
}

/** The unit size for an ATT MTU: ATT_MTU - 3, at most the largest unit, at least 20.
 * @param b the binding @param att the ATT MTU @return the unit size */
static uint32_t unit_of(const tpp_bt_binding *b, int32_t att) {
    const uint32_t u = att > 3 ? (uint32_t)att - 3u : 0u;
    return u < TPP_BT_UNIT_MIN ? TPP_BT_UNIT_MIN : (u > b->max_unit ? b->max_unit : u);
}

/** A central connected: every connection starts at 20, whatever the one before had.
 * @param b the binding @param generation the generation of the connection */
static void connected(tpp_bt_binding *b, uint8_t generation) {
    down(b);
    b->gen = generation;
    b->connected = 1u;
    b->subscribed = b->failed = b->reup = 0u;
    b->unit = TPP_BT_UNIT_MIN;
    b->retry_at = 0u;
}

/** The central went away: the link goes down and the unit is the smallest again, until
 * the next connection agrees on an MTU. @param b the binding */
static void disconnected(tpp_bt_binding *b) {
    down(b);
    b->connected = b->subscribed = b->failed = b->reup = 0u;
    b->unit = TPP_BT_UNIT_MIN;
}

/** "Up" is the subscription that the stack reported; a new one also ends a failure (use).
 * @param b the binding @param on non-zero when the central subscribed, 0 when it stopped
 */
static void subscribed(tpp_bt_binding *b, int on) {
    b->failed = 0u;
    b->subscribed = on != 0 ? 1u : 0u;
    if (on == 0) {
        down(b);
    } else if (b->up == 0u) {
        b->up = 1u;
        raise(b, TPP_LINK_CONN_UP, b->unit);
    }
}

/** The ATT MTU changed: a new unit size, which an up link reports as a UNIT event.
 * @param b the binding @param att the new ATT MTU */
static void mtu(tpp_bt_binding *b, int32_t att) {
    const uint32_t u = unit_of(b, att);
    if (u != b->unit) {
        b->unit = u;
        if (b->up != 0u) {
            raise(b, TPP_LINK_CONN_UNIT, u);
        }
    }
}

/** The report of the open notification: taken, "not now" (offer it again, a millisecond
 * later) or a failure. @param b the binding @param value 0, WOULD_BLOCK or another error,
 * as the stack reported it */
static void notified(tpp_bt_binding *b, int32_t value) {
    if (b->note != TPP_BT_NOTE_OPEN) {
        return;
    }
    if (value == 0) {
        b->note = TPP_BT_NOTE_DONE;
    } else {
        b->note = TPP_BT_NOTE_NONE;
        if (value == TPP_LINK_E_WOULD_BLOCK) {
            b->retry_at = tpp_os_now_ms() + 1u;
        } else {
            tpp_bt_fail(b);
        }
    }
}

/** The record in rec: used up, except a write that is to go to Link, which stays
 * (pend_unit). @param b the binding */
static void apply(tpp_bt_binding *b) {
    tpp_bt_record r;
    memcpy(&r, b->rec, sizeof r);
    const uint32_t kept = b->pend;
    b->pend = 0u;
    if (r.kind == TPP_BT_CONNECTED) {
        connected(b, r.generation);
    } else if (b->connected == 0u || r.generation != b->gen ||
               (r.kind != TPP_BT_DISCONNECTED && b->failed != 0u && b->owns != 0u)) {
        return; /* a record of a connection that is over; or connect: after a failure only
                   the end of the connection counts */
    } else if (r.kind == TPP_BT_DISCONNECTED) {
        disconnected(b);
    } else if (r.kind == TPP_BT_SUBSCRIBED) {
        subscribed(b, r.value != 0);
    } else if (r.kind == TPP_BT_MTU) {
        mtu(b, r.value);
    } else if (r.kind == TPP_BT_NOTIFIED) {
        notified(b, r.value);
    } else if (r.kind == TPP_BT_WRITE && r.len > b->unit) {
        tpp_bt_fail(b); /* longer than the unit size */
    } else if (r.kind == TPP_BT_WRITE && b->up != 0u && b->failed == 0u && r.len != 0u) {
        b->pend = kept;
        b->pend_unit = 1u;
    }
}

/** Takes the next unit that the stack's task handed over into the receive buffer; 1 when
 * one was taken. @param b the binding @return 1 when a unit was taken, else 0 */
static int fill(tpp_bt_binding *b) {
    uint32_t n = 0u;
    if (tpp_link_handover_get(&b->sink.queue, b->rec, TPP_BT_HEAD + b->sink.cap, &n) !=
            TPP_LINK_OK ||
        n < TPP_BT_HEAD) {
        return 0;
    }
    b->pend = n;
    return 1;
}

/** Everything that was queued before a refused record has been read: the transport goes
 * down, so that no loss is silent. @param b the binding */
static void lost(tpp_bt_binding *b) {
    if (b->connected == 0u) {
        return;
    }
    if (b->owns != 0u) {
        tpp_bt_fail(b);
    } else if (b->up != 0u) {
        down(b); /* use never ends the connection: it comes up again, as a new session,
                    when the queue is read and the subscription stands */
        b->reup = 1u;
    }
}

/** The queue is empty after a loss of the use kind: up again. @param b the binding
 * @return 1 when the link came up again, else 0 */
static int again(tpp_bt_binding *b) {
    const int ok = b->connected != 0u && b->subscribed != 0u && b->failed == 0u;
    b->reup = 0u;
    if (ok) {
        b->up = 1u;
        raise(b, TPP_LINK_CONN_UP, b->unit);
    }
    return ok;
}

int tpp_bt_next(tpp_bt_binding *b) {
    for (;;) {
        if (b->ev_kind != 0u) {
            return TPP_BT_EVENT;
        }
        if (b->pend != 0u && b->pend_unit == 0u) {
            apply(b);
        } else if (b->pend != 0u) {
            if (b->up != 0u && b->failed == 0u) {
                return TPP_BT_UNIT;
            }
            b->pend = b->pend_unit = 0u; /* the connection ended under a unit that waited:
                                            it does not pass the DOWN */
        } else {
            const unsigned flag = tpp_link_word_load(
                &b->sink.lost); /* before the read: what is queued now is "before" */
            if (fill(b) != 0) {
                continue;
            }
            if (flag != 0u) {
                tpp_link_word_store(&b->sink.lost, 0u);
                lost(b);
            } else if (b->reup == 0u || !again(b)) {
                return TPP_BT_NONE;
            }
        }
    }
}

int tpp_bt_ready(tpp_bt_binding *b) {
    return b->ev_kind != 0u || b->pend != 0u || tpp_link_word_load(&b->sink.lost) != 0u ||
           fill(b) != 0;
}
