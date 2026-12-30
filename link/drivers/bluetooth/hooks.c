// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/hooks.c The transport operations, the two hooks and the
 * close of the Bluetooth binding, and connect's take of the stack that the close gives
 * back; see binding.h. Application task only. @ingroup link_bluetooth */
#include <string.h>

#include "link/drivers/bluetooth/binding.h"
#include "link/drivers/bluetooth/connect.h"
#include "link/drivers/bluetooth/hooks.h"

/* The binding lives in the caller's memory that connect.c counts, and a conn's slot holds
 * its address (tpp_bt_of). */
TPP_LINK_STATIC_ASSERT(sizeof(tpp_bt_binding) <= TPP_LINK_BLUETOOTH_STATE_BYTES,
                       "the state of the binding fits what the C++ Memory counts");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_bt_binding *) <= TPP_LINK_CONN_SLOT_BYTES,
                       "the slot of a conn holds the address of the binding");

tpp_bt_binding *tpp_bt_of(void *slot) {
    tpp_bt_binding *b = NULL;
    memcpy((void *)&b, slot, sizeof(tpp_bt_binding *));
    return b;
}

int32_t tpp_bt_events(void *state, tpp_link_conn_event *event) {
    tpp_bt_binding *b = tpp_bt_of(state);
    if (b == NULL || event == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_bt_next(b) != TPP_BT_EVENT) {
        return 0;
    }
    event->kind = b->ev_kind;
    event->unit = b->ev_unit;
    b->told =
        b->ev_kind == TPP_LINK_CONN_DOWN ? 0u : b->ev_unit; /* the size that Link knows */
    b->ev_kind = 0u;
    return 1;
}

int32_t tpp_bt_wait(void *state, uint64_t until_ms) {
    tpp_bt_binding *b = tpp_bt_of(state);
    if (b == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_bt_ready(b) == 0) {
        (void)tpp_os_signal_wait(
            &b->sink.signal,
            until_ms); /* a wake that came before is kept: it ends this at once */
    }
    return TPP_LINK_OK;
}

int32_t tpp_bt_wake(void *state) {
    tpp_bt_binding *b = tpp_bt_of(state);
    if (b == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_os_signal_wake(
        &b->sink.signal); /* the signal that a post wakes too: a post and a wake that both
                             come before the wait end one wait */
    return TPP_LINK_OK;
}

/** One unit that Link took, to the stack: a notification is opened, and the unit is
   refused (WOULD_BLOCK) until the stack reported it; the pump offers it again and it is
   then taken. A connection that is down takes every unit and sends none: the DOWN tells
   Link. @param user the binding @param unit the unit @param len its bytes @return
   TPP_LINK_OK, or WOULD_BLOCK to be offered again */
static int32_t send(void *user, const uint8_t *unit, uint32_t len) {
    tpp_bt_binding *b = (tpp_bt_binding *)user;
    if (b->up == 0u || b->failed != 0u) {
        return TPP_LINK_OK;
    }
    if (b->note == TPP_BT_NOTE_DONE) {
        b->note = TPP_BT_NOTE_NONE;
        b->refused = 0u;
        return TPP_LINK_OK;
    }
    if (b->note == TPP_BT_NOTE_OPEN) {
        b->refused = len;
        return TPP_LINK_E_WOULD_BLOCK;
    }
    if (len > b->told) {
        /* The unit that the pump kept across a fall of the size (refused before it, so
           offered again unchanged) belongs to a session that the new size ends (spec.md
           section 4.2); any other unit made for a larger size than Link was given is a
           fault: the connection ends, the next one starts at 20. */
        if (len != b->refused) {
            tpp_bt_fail(b);
        }
        b->refused = 0u;
        return TPP_LINK_OK;
    }
    if (len > b->unit) {
        return TPP_LINK_OK; /* the size fell and Link has not been told yet: the message
                               of this unit is ended by the report that follows */
    }
    b->refused = len;
    if (tpp_os_now_ms() < b->retry_at) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    b->note = TPP_BT_NOTE_OPEN; /* before the call: the report may come inside it */
    if (tpp_bt_port_notify(b->port, unit, len) != TPP_LINK_OK) {
        tpp_bt_fail(b); /* nothing will be reported */
    }
    return b->up != 0u ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_OK;
}

/** One received unit, when the next thing in the queue is one; an event comes first (a
 * received unit never passes a DOWN). @param user the binding @param buf receives the
 * unit @param cap its bytes @param len receives the unit's bytes, 0 for none @return
 * TPP_LINK_OK */
static int32_t receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_bt_binding *b = (tpp_bt_binding *)user;
    *len = 0u;
    if (tpp_bt_next(b) != TPP_BT_UNIT) {
        return TPP_LINK_OK;
    }
    const uint32_t n = b->pend - TPP_BT_HEAD;
    if (n > cap) {
        tpp_bt_fail(
            b); /* more than Link's buffer takes: its HELLO said what it receives */
    } else {
        memcpy(buf, b->rec + TPP_BT_HEAD, n);
        *len = n;
    }
    b->pend = b->pend_unit = 0u;
    return TPP_LINK_OK;
}

void tpp_bt_ops(tpp_bt_binding *b, tpp_link_transport_ops *ops) {
    memset(ops, 0, sizeof *ops);
    ops->struct_size = (uint32_t)sizeof *ops;
    ops->abi_version = TPP_LINK_ABI_VERSION;
    ops->user = b;
    ops->send = send;
    ops->receive = receive;
    ops->mtu = b->max_unit; /* the largest unit; every connection starts at 20 and the
                               size comes with the UP */
    ops->flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED |
                 TPP_LINK_T_RELIABLE;
}

int32_t tpp_bt_take_stack(tpp_bt_binding *b, const char *name,
                          const tpp_link_bluetooth_options *o) {
    int32_t rc = tpp_bt_port_register(b->port, o->encrypted != 0u ? 1u : 0u);
    if (rc == TPP_LINK_OK) {
        rc = tpp_bt_port_bind(b->port, &b->sink);
    }
    if (rc == TPP_LINK_OK) {
        rc = tpp_bt_port_start(b->port, name);
        if (rc != TPP_LINK_OK) {
            (void)tpp_bt_port_bind(b->port, NULL);
        }
    }
    if (rc == TPP_LINK_E_IO && o->os_error != NULL) {
        *o->os_error = tpp_bt_port_error(b->port);
    }
    return rc;
}

void tpp_bt_close_slot(void *state) {
    tpp_bt_binding *b = tpp_bt_of(state);
    if (b != NULL) {
        if (b->owns != 0u) {
            tpp_bt_port_stop(b->port);
        }
        (void)tpp_bt_port_bind(b->port, NULL);
        tpp_os_signal_deinit(&b->sink.signal);
        memset(b, 0, sizeof *b);
    }
}
