// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/events/answer.c
 * The part of the events module that calls no application callback: the count of a
 * refused message, the ACK status that answers a handler's result, and the pending-loss
 * mark.
 * @ingroup link_events */
#include "tpp/link/core/events/events.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_cnt_refused(tpp_link *l, uint32_t ack_status) {
    static const uint8_t ids[8] = {0u,
                                   TPP_LINK_C_REFUSED_BUSY,
                                   TPP_LINK_C_REFUSED_TOO_LARGE,
                                   TPP_LINK_C_REFUSED_UNKNOWN_ID,
                                   TPP_LINK_C_REFUSED_UNSUPPORTED,
                                   TPP_LINK_C_REFUSED_NOT_OPEN,
                                   TPP_LINK_C_REFUSED_NO_HANDLER,
                                   TPP_LINK_C_REFUSED_MALFORMED};
    if (TPP_LINK_SECURITY && ack_status == 8u) {
        tpp_link_cnt_inc(l, TPP_LINK_C_AUTH);
        return TPP_LINK_OK;
    } /* AUTH: counted by that name (3.6) */
    if (ack_status < 1u || ack_status > 7u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_link_cnt_inc(l, ids[ack_status]);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_answer(tpp_link *l, int32_t result, uint32_t *status) {
    if (status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    switch (result) { /* the final ACK statuses of spec.md section 3.3 (packet.h names
                         them; this module sits below it): */
        case TPP_LINK_OK:
            *status = 0u;
            break; /* OK */
        case TPP_LINK_E_BUSY:
            *status = 1u;
            break; /* BUSY */
        case TPP_LINK_E_UNKNOWN_ID:
            *status = 3u;
            break; /* UNKNOWN_ID */
        case TPP_LINK_E_UNSUPPORTED:
            *status = 4u;
            break; /* UNSUPPORTED */
        case TPP_LINK_E_NO_HANDLER:
            *status = 6u;
            break; /* NO_HANDLER */
        case TPP_LINK_E_INVALID_ARGUMENT:
            *status = 7u;
            break; /* MALFORMED: the C API has one code for it (api.md section 6.1) */
        default:
            *status =
                7u; /* MALFORMED: a result Link cannot use is answered so and counted */
            tpp_link_cnt_inc(l, TPP_LINK_C_HANDLER_BAD_RESULT);
            break;
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_request_loss(tpp_link *l, uint32_t cause) {
    if ((l->session.flags2 & TPP_LINK_SF2_LOST_PENDING) ==
        0u) { /* the first cause stands */
        l->session.loss_cause = (uint8_t)(cause > 255u ? 255u : cause);
        l->session.flags2 = (uint8_t)(l->session.flags2 | TPP_LINK_SF2_LOST_PENDING);
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_take_loss(tpp_link *l, uint32_t *cause) {
    if (cause == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if ((l->session.flags2 & TPP_LINK_SF2_LOST_PENDING) == 0u) {
        return TPP_LINK_E_NOT_FOUND;
    }
    *cause = l->session.loss_cause;
    l->session.flags2 =
        (uint8_t)(l->session.flags2 & (uint8_t)~TPP_LINK_SF2_LOST_PENDING);
    return TPP_LINK_OK;
}
