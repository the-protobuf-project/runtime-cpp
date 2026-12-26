/**
 * @file messages.c
 * Stub of the messages module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see messages.h).
 */
#include "tpp/link/core/messages.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_msg_status(uint32_t ack_status, uint32_t *rpc) {
    /* TODO(core): Maps a final ACK status (spec.md section 7.5) to the call status of the caller; *rpc is a... */
    TPP_LINK_UNUSED(ack_status);
    TPP_LINK_UNUSED(rpc);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_msg_admit(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h, uint32_t *status) {
    /* TODO(core): Admission of a first fragment or whole message (spec.md section 5.4 steps 2 to 8): ACKREQ rules... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(p);
    TPP_LINK_UNUSED(h);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_msg_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    /* TODO(core): Completion (spec.md section 7.3): delivers a PUBLISH to on_message, a REQUEST to the callee, a REPLY... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(m);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_msg_publish(tpp_link *l, const tpp_link_publish_args *a) {
    /* TODO(core): Checks and queues a publish (state, channel, flags, id, codec, size), then hands it to the transmit... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(a);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_msg_tx_done(tpp_link *l, const tpp_link_tx_done *d) {
    /* TODO(core): Reports a finished own message: on_result of a publish, the call tables for a REQUEST, REPLY or... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(d);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_msg_fail_all(tpp_link *l) {
    /* TODO(core): A session loss: completes every own message in flight and every open call with UNAVAILABLE (no... */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}
