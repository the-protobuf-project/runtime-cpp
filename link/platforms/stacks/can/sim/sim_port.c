// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/sim/sim_port.c
 * The functions of the CAN port (can.h) over a simulated bus: the state of a tpp_can is
 * the bus and the number of the node.
 * @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/can/sim/sim_node.h"
#include "tpp/link/codes.h"

/** The bus and the node of a port; NULL for a closed one. @param c the port @param bus
 * where the bus goes, when the port is open @return the node, or NULL */
static tpp_can_sim_node *node_of(const tpp_can *c, tpp_can_sim **bus) {
    tpp_can_sim_ref ref;
    memcpy(&ref, c->bytes, sizeof ref);
    if (ref.bus == NULL) {
        return NULL;
    }
    *bus = ref.bus;
    return &ref.bus->node[ref.node];
}

int32_t tpp_can_open(tpp_can *c, const char *name) {
    (void)c;
    (void)name;
    return TPP_LINK_E_UNSUPPORTED; /* a simulated port is made by tpp_can_sim_attach */
}

int32_t tpp_can_adopt(tpp_can *c, int handle) {
    (void)c;
    (void)handle;
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    (void)c;
    (void)f;
    (void)n;
    return TPP_LINK_OK; /* every frame passes: the driver checks the identifier itself */
}

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    tpp_can_sim *bus = NULL;
    tpp_can_sim_node *n = node_of(c, &bus);
    if (n == NULL || f == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (n->state != TPP_CAN_ERROR_ACTIVE && n->state != TPP_CAN_ERROR_PASSIVE) {
        return TPP_LINK_E_IO;
    }
    if ((f->flags & TPP_CAN_F_FD) != 0u && n->classic_only) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (n->txn >= TPP_CAN_SIM_TXQ) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    n->txq[n->txn] = *f;
    n->txtag[n->txn] = tag;
    { /* a frame written in millisecond now is ready at the start of it: the frames that
         fit before its end are carried by the next run */
        const uint64_t start = bus->now_ms > 0u ? (bus->now_ms - 1u) * 1000u : 0u;
        n->txat[n->txn++] = bus->bus_us > start ? bus->bus_us : start;
    }
    return TPP_LINK_OK;
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    tpp_can_sim *bus = NULL;
    tpp_can_sim_node *n = node_of(c, &bus);
    if (n == NULL || n->count == 0u) {
        return 0;
    }
    *ev = n->ev[n->head];
    n->head = (n->head + 1u) % TPP_CAN_SIM_EVENTS;
    n->count--;
    if (ev->kind == TPP_CAN_EV_FRAME) {
        n->frames_waiting--;
    }
    return 1;
}

int32_t tpp_can_abort(tpp_can *c) {
    tpp_can_sim *bus = NULL;
    tpp_can_sim_node *n = node_of(c, &bus);
    const uint32_t dropped = n != NULL ? n->txn : 0u;
    if (n != NULL) {
        tpp_can_sim_flush(n);
    }
    return (int32_t)dropped;
}

int32_t tpp_can_recover(tpp_can *c) {
    tpp_can_sim *bus = NULL;
    tpp_can_sim_node *n = node_of(c, &bus);
    tpp_can_event e;
    if (n == NULL || n->state != TPP_CAN_BUS_OFF) {
        return TPP_LINK_E_BAD_STATE;
    }
    memset(&e, 0, sizeof e);
    n->tec = 0;
    n->recover_at_us = 0;
    n->state = TPP_CAN_ERROR_ACTIVE;
    e.kind = TPP_CAN_EV_STATE;
    e.state = TPP_CAN_ERROR_ACTIVE;
    tpp_can_sim_push(n, &e);
    return TPP_LINK_OK;
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    (void)c;
    (void)until_ms;
    return TPP_LINK_OK; /* virtual time: the test moves it */
}

uint32_t tpp_can_caps(const tpp_can *c) {
    tpp_can_sim *bus = NULL;
    const tpp_can_sim_node *n = node_of(c, &bus);
    return n == NULL ? 0u
                     : ((n->classic_only ? 0u : TPP_CAN_CAP_FD) |
                        (n->auto_recover ? TPP_CAN_CAP_AUTO_RECOVER : 0u));
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    tpp_can_sim *bus = NULL;
    return node_of(c, &bus) == NULL ? 0u : bus->now_ms;
}

void tpp_can_close(tpp_can *c) {
    memset(c, 0, sizeof *c);
}
