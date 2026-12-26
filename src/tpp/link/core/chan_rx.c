/**
 * @file chan_rx.c
 * Stub of the chan_rx module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see chan_rx.h).
 */
#include "tpp/link/core/chan_rx.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_chrx_seq(tpp_link *l, const tpp_link_pkt *p, uint32_t *verdict) {
    /* TODO(core): Applies the sequence rules to a DATA packet. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(p);
    TPP_LINK_UNUSED(verdict);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_done(tpp_link *l, uint32_t channel, uint32_t status) {
    /* TODO(core): Records the final status of the current acknowledged message of channel: last_status, finished... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_fragment(tpp_link *l, const tpp_link_pkt *p, const tpp_link_msg_head *h, uint32_t *outcome,
                               tpp_link_rx_msg *msg) {
    /* TODO(core): Handles a FRAG packet that passed the sequence rules, by the table of spec.md section 6.2: takes a... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(p);
    TPP_LINK_UNUSED(h);
    TPP_LINK_UNUSED(outcome);
    TPP_LINK_UNUSED(msg);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_free(tpp_link *l, uint32_t slot) {
    /* TODO(core): Frees reassembly slot i (after delivery, a whole current message of its key, or a gap of a... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(slot);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_expire(tpp_link *l) {
    /* TODO(core): Frees the slots whose reassembly timer expired (silent; the timer does not consume the seq). */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_next_ack(tpp_link *l, tpp_link_pkt *ack) {
    /* TODO(core): Builds the pending ACK to send next: lowest channel first, final before progress, the absent-channel... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(ack);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_absent(tpp_link *l, uint32_t channel, uint32_t seq) {
    /* TODO(core): Marks the global answer UNSUPPORTED for DATA with ACKREQ on a channel this side does not have... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    TPP_LINK_UNUSED(seq);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_deadline(const tpp_link *l, uint32_t *when) {
    /* TODO(core): The earliest reassembly timer, in wrapping milliseconds; NOT_FOUND when no slot is filling. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_chrx_clear(tpp_link *l) {
    /* TODO(core): Clears every sequence state, slot and pending ACK (a new session, spec.md section 8.7). */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}
