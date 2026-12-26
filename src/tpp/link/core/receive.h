/**
 * @file receive.h
 * The receive pipeline (spec.md section 3.5): deframing, CRC, parse, dispatch by type and state, and for DATA the orchestration of
 * channel receive, admission, delivery and the final answer. It is the only module that calls both the session and the data groups.
 * A stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_RECEIVE_H_
#define TPP_LINK_CORE_RECEIVE_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * tpp_link_receive after the argument checks: on a datagram binding the bytes are one unit, on a stream binding any chunk fed to the
 * frame splitter. An empty unit is dropped (EMPTY_FRAME). Then tpp_link_rx_unit for every unit, then the loss and CAN_SEND settling.
 */
int32_t tpp_link_rx_input(tpp_link *l, const uint8_t *data, uint32_t len);

/**
 * One deframed unit (spec.md section 3.5 steps 2 to 7): control byte checks, CRC trailer strip and check (prefix from the nonces),
 * OVERSIZE against max_packet, parse, then HELLO to the session, DATA to tpp_link_rx_data, ACK to tpp_link_rx_ack. Counts packets_in.
 */
int32_t tpp_link_rx_unit(tpp_link *l, uint8_t *unit, uint32_t len);

/**
 * A parsed DATA packet in ESTABLISHED or OPEN: absent channel (5.1), then per packet: sequence verdict (chan_rx), admission
 * (messages, 5.4), fragment handling (chan_rx, 6.2), delivery (messages, 7.3), tpp_link_chrx_done with the final status, and the refused
 * counters. In states CLOSED and HELLO it drops (NOT_ESTABLISHED) and, in HELLO, applies the stray rule.
 */
int32_t tpp_link_rx_data(tpp_link *l, const tpp_link_pkt *p);

/** A parsed ACK packet: absent channel (drop NO_CHANNEL), then tpp_link_chtx_on_ack and the report of a finished message (messages, setup). */
int32_t tpp_link_rx_ack(tpp_link *l, const tpp_link_pkt *p);

/** After every entry point: acts on a pending loss request (tpp_link_session_lose) and raises CAN_SEND events for channels that freed up. */
int32_t tpp_link_rx_settle(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_RECEIVE_H_ */
