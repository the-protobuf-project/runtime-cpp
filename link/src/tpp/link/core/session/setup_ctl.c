// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/setup_ctl.c
 * The session layer, part two (c): the channel 0 control opcodes (spec.md section 5.5
 * and 8.5): delivery of SETUP, PING and CLOSE at completion, and the local PING with its
 * call 0 result (section 7.5).
 * @ingroup link_session */
#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/security/sec.h"

int32_t tpp_link_ctl_deliver(tpp_link *l, uint32_t opcode, const uint8_t *payload,
                             uint32_t len, uint32_t *status) {
    if (status == NULL || (payload == NULL && len > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *status = (uint32_t)TPP_LINK_AS_OK;
#if TPP_LINK_SECURITY
    if (opcode == (uint32_t)TPP_LINK_OP_SECURE &&
        tpp_link_sec_required(l)) { /* the handshake message (spec.md section 10.3) */
        (void)tpp_link_sec_deliver(l, payload, len, status);
        if (tpp_link_sec_want_setup(l)) {
            (void)tpp_link_setup_queue(
                l); /* the initiator is keyed now and its message 1 is acknowledged */
        }
        return TPP_LINK_OK;
    }
#endif
    if (opcode == (uint32_t)TPP_LINK_OP_SETUP) {
        return tpp_link_setup_receive(l, payload != NULL ? payload : (const uint8_t *)"",
                                      len, status);
    }
    if (opcode == (uint32_t)TPP_LINK_OP_PING) {
        *status = len > 8u ? (uint32_t)TPP_LINK_AS_MALFORMED
                           : (uint32_t)TPP_LINK_AS_OK; /* its content is ignored */
    } else if (opcode == (uint32_t)TPP_LINK_OP_CLOSE) {
        (void)tpp_link_ev_request_loss(
            l, (uint32_t)TPP_LINK_LOST_CLOSE); /* the lost-session step runs when the
                                                  packet is done */
    } else {
        *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_ctl_ping(tpp_link *l, void *user, tpp_link_result_fn on_result) {
    tpp_link_tx_req r;
    uint32_t slot = 0u;
    int32_t rc;
    if (l->session.state != TPP_LINK_STATE_ESTABLISHED &&
        l->session.state != TPP_LINK_STATE_OPEN) {
        return TPP_LINK_E_NOT_OPEN;
    }
    if (l->session.ping_state != TPP_LINK_PS_IDLE) {
        tpp_link_cnt_inc(l, TPP_LINK_C_WOULD_BLOCK);
        l->session.can_send = 1u;
        return TPP_LINK_E_WOULD_BLOCK;
    }
    memset(&r, 0, sizeof r);
    r.kind = (uint8_t)TPP_LINK_OP_PING;
    r.ackreq = 1u;
    rc = tpp_link_chtx_queue(l, &r, &slot);
    if (rc == TPP_LINK_OK) {
        l->session.ping_state = (uint8_t)TPP_LINK_PS_IN_FLIGHT;
        l->session.ping_user = user;
        l->session.ping_on_result = on_result;
    }
    return rc;
}

/** The call status of a final ACK status (spec.md section 7.5); 0 is OK.
 * @param ack_status the final ACK status @return the call status */
static uint32_t map_status(uint32_t ack_status) {
    switch (ack_status) {
        case TPP_LINK_AS_OK:
            return 0u;
        case TPP_LINK_AS_BUSY:
            return (uint32_t)TPP_LINK_STATUS_RESOURCE_EXHAUSTED;
        case TPP_LINK_AS_TOO_LARGE:
        case TPP_LINK_AS_MALFORMED:
            return (uint32_t)TPP_LINK_STATUS_INVALID_ARGUMENT;
        case TPP_LINK_AS_NOT_OPEN:
            return (uint32_t)TPP_LINK_STATUS_FAILED_PRECONDITION;
        case TPP_LINK_AS_UNKNOWN_ID:
        case TPP_LINK_AS_NO_HANDLER:
        case TPP_LINK_AS_UNSUPPORTED:
            return (uint32_t)TPP_LINK_STATUS_UNIMPLEMENTED;
        default:
            return (uint32_t)TPP_LINK_STATUS_INTERNAL; /* 8..15 are reserved */
    }
}

int32_t tpp_link_ctl_ping_done(tpp_link *l, uint32_t ack_status, int32_t lost) {
    tpp_link_session *s = &l->session;
    void *user = s->ping_user;
    tpp_link_result_fn fn = s->ping_on_result;
    if (s->ping_state == TPP_LINK_PS_IDLE) {
        return TPP_LINK_E_NOT_FOUND;
    }
    s->ping_state = (uint8_t)TPP_LINK_PS_IDLE;
    s->ping_user = NULL;
    s->ping_on_result = NULL;
    (void)tpp_link_ev_result(
        l, fn, user, 0u,
        lost != 0 ? (uint32_t)TPP_LINK_STATUS_UNAVAILABLE : map_status(ack_status), NULL,
        0u);
    return TPP_LINK_OK;
}
