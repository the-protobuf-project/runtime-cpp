/**
 * @file scheduler.c
 * Stub of the scheduler module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see scheduler.h).
 */
#include "tpp/link/core/scheduler.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_sched_next(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    /* TODO(core): tpp_link_poll_send after the argument checks: picks at most one packet by the order of spec.md... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_sched_frame(tpp_link *l, const uint8_t *packet, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len) {
    /* TODO(core): Frames one packet for the wire into out: the packet alone on a datagram binding with integrity and... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(packet);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_sched_packet_size(const tpp_link *l, uint32_t *size) {
    /* TODO(core): The packet size S of a new message: min(local usable size, peer max_packet), read when its first... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(size);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_sched_set_mtu(tpp_link *l, uint32_t mtu) {
    /* TODO(core): tpp_link_set_mtu after the argument checks: the unit size now; a message started later uses it, one... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(mtu);
    return TPP_LINK_E_UNSUPPORTED;
}
