/**
 * @file chan_tx.c
 * Stub of the chan_tx module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see chan_tx.h).
 */
#include "tpp/link/core/chan_tx.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_chtx_queue(tpp_link *l, const tpp_link_tx_req *r, uint32_t *slot) {
    /* TODO(core): Accepts a message into a transmit slot and gives it the next seq of its space. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(r);
    TPP_LINK_UNUSED(slot);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_queue_cancel(tpp_link *l, uint32_t channel, uint32_t call_index) {
    /* TODO(core): Queues the CANCEL of issued call call_index on channel; it needs no slot and takes the in-flight... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    TPP_LINK_UNUSED(call_index);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_drop(tpp_link *l, uint32_t slot) {
    /* TODO(core): Drops a message that is queued and not yet taken (a call cancelled before its REQUEST was sent) and... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(slot);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    /* TODO(core): Builds the next DATA packet of the lowest-numbered channel that has one ready (spec.md section 5.5... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_on_ack(tpp_link *l, const tpp_link_pkt *ack, tpp_link_tx_done *done) {
    /* TODO(core): Handles an ACK packet (spec.md section 6.3). */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(ack);
    TPP_LINK_UNUSED(done);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_on_timer(tpp_link *l, uint32_t channel, tpp_link_tx_done *done) {
    /* TODO(core): Runs the timer of channel if due: retransmit from the acked offset with a doubled timeout, resend... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    TPP_LINK_UNUSED(done);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_deadline(const tpp_link *l, uint32_t *when) {
    /* TODO(core): The earliest retransmission or BUSY timer, in wrapping milliseconds; NOT_FOUND when none runs. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_can_send(const tpp_link *l, uint32_t channel) {
    /* TODO(core): True (OK) when the channel has no acknowledged message in flight and a slot is free; WOULD_BLOCK... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chtx_clear(tpp_link *l) {
    /* TODO(core): Frees every slot and clears every sender state; reports nothing (the message layer fails its entries... */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}
