/**
 * @file receive.c
 * Stub of the receive module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see receive.h).
 */
#include "tpp/link/core/receive.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_rx_input(tpp_link *l, const uint8_t *data, uint32_t len) {
    /* TODO(core): tpp_link_receive after the argument checks: on a datagram binding the bytes are one unit, on a... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(data);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_rx_unit(tpp_link *l, uint8_t *unit, uint32_t len) {
    /* TODO(core): One deframed unit (spec.md section 3.5 steps 2 to 7): control byte checks, CRC trailer strip and... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(unit);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_rx_data(tpp_link *l, const tpp_link_pkt *p) {
    /* TODO(core): A parsed DATA packet in ESTABLISHED or OPEN: absent channel (5.1), then per packet: sequence verdict... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(p);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_rx_ack(tpp_link *l, const tpp_link_pkt *p) {
    /* TODO(core): A parsed ACK packet: absent channel (drop NO_CHANNEL), then tpp_link_chtx_on_ack and the report of a... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(p);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_rx_settle(tpp_link *l) {
    /* TODO(core): After every entry point: acts on a pending loss request (tpp_link_session_lose) and raises CAN_SEND... */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}
