// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/report.c
 * Routes the end of an own message to its owner (spec.md sections 6.3 and 7.5): see
 * report.h.
 * @ingroup link_receive */
#include "tpp/link/core/io/receive/report.h"

#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/session/setup.h"
#include "tpp/link/security/sec.h"

int32_t tpp_link_tx_report(tpp_link *l, const tpp_link_tx_done *done) {
#if TPP_LINK_SECURITY
    if (done->channel == 0u && done->kind == (uint8_t)TPP_LINK_OP_SECURE &&
        tpp_link_sec_required(l)) {
        tpp_link_sec_acked(l,
                           done->status); /* the own SECURE message ended: acknowledged,
                                             or refused (spec.md section 8.6) */
        if (tpp_link_sec_want_setup(l)) {
            (void)tpp_link_setup_queue(l);
        }
    } else
#endif
        if (done->channel == 0u && done->kind == (uint8_t)TPP_LINK_OP_SETUP) {
        (void)tpp_link_setup_acked(l, done->status);
    } else if (done->channel == 0u && done->kind == (uint8_t)TPP_LINK_OP_PING) {
        (void)tpp_link_ctl_ping_done(l, done->status, 0);
    } else {
        (void)tpp_link_msg_tx_done(l, done);
    }
    return tpp_link_chtx_notify(l, done->channel);
}
