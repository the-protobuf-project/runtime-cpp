/**
 * @file report.c
 * Routes the end of an own message to its owner (spec.md sections 6.3 and 7.5): see report.h.
 */
#include "tpp/link/core/report.h"

#include "tpp/link/core/messages.h"
#include "tpp/link/core/packet.h"
#include "tpp/link/core/setup.h"

int32_t tpp_link_tx_report(tpp_link *l, const tpp_link_tx_done *done) {
    if (done->channel == 0u && done->kind == (uint8_t)TPP_LINK_OP_SETUP) {
        (void)tpp_link_setup_acked(l, done->status);
    } else if (done->channel == 0u && done->kind == (uint8_t)TPP_LINK_OP_PING) {
        (void)tpp_link_ctl_ping_done(l, done->status, 0);
    } else {
        (void)tpp_link_msg_tx_done(l, done);
    }
    return tpp_link_chtx_notify(l, done->channel);
}
