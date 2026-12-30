// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/receive.h
 * The receive pipeline (spec.md section 3.5): deframing, CRC, parse, dispatch by type and
 * state, and for DATA the orchestration of channel receive, admission, delivery and the
 * final answer. It is the only module that calls both the session and the data groups.
 * receive.c holds deframing, the settle step, section 3.5 for one unit and the ACK entry
 * point; rx_data.c and rx_admit.c hold the DATA entry point and the admission checks of
 * section 5.4 that belong to the channel layer (the id and the call entry are
 * messages.h).
 * @ingroup link_receive */
#ifndef TPP_LINK_CORE_RECEIVE_H_
#define TPP_LINK_CORE_RECEIVE_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * tpp_link_receive after the argument checks: runs the due timers, then on a datagram
 * binding the bytes are one unit, on a stream binding any chunk fed to the frame
 * splitter. An empty unit or frame is dropped (EMPTY_FRAME); a frame that overflows the
 * frame buffer is FRAME_TOO_LONG and one that does not decode is COBS (neither counts as
 * a unit in PACKETS_IN). tpp_link_rx_unit for every unit, each followed by the settling
 * of a loss it asked for. Always OK for input that is merely bad.
 * @param l the link @param data the bytes received @param len the bytes at data @return
 * TPP_LINK_OK
 */
int32_t tpp_link_rx_input(tpp_link *l, const uint8_t *data, uint32_t len);

/**
 * One chunk of a stream (rx_stream.c): the frame splitter keeps its state between calls,
 * and every frame that completes is decoded in place and handed to tpp_link_rx_unit,
 * followed by the settling of a loss it asked for. Only a stream link
 * (tpp_link_cfg_stream) is fed; with the build option TPP_LINK_STREAM 0 there is no such
 * link and this does nothing.
 * @param l the link @param data the chunk @param len the bytes at data
 */
void tpp_link_rx_feed(tpp_link *l, const uint8_t *data, uint32_t len);

/**
 * One deframed unit (spec.md section 3.5 steps 1 to 7): empty, control byte checks, CRC
 * trailer strip and check (prefix from the nonces), OVERSIZE against max_packet, parse,
 * then by type and state: HELLO to the session (NOT_ESTABLISHED in CLOSED), DATA and ACK
 * dropped (NOT_ESTABLISHED, and in HELLO the stray rule) before ESTABLISHED, else to
 * tpp_link_rx_data and tpp_link_rx_ack. Counts packets_in. unit is read only (it was a
 * mutable pointer in the scaffold; nothing here writes to it).
 * @param l the link @param unit the unit @param len the bytes at unit @return TPP_LINK_OK
 */
int32_t tpp_link_rx_unit(tpp_link *l, const uint8_t *unit, uint32_t len);

/**
 * A parsed DATA packet in ESTABLISHED or OPEN (tpp_link_rx_unit has already dropped it in
 * CLOSED and HELLO): absent channel (5.1), then per packet: sequence verdict (chan_rx),
 * admission (messages, 5.4), fragment handling (chan_rx, 6.2), delivery (messages, 7.3),
 * tpp_link_chrx_done with the final status, and the refused counters.
 * @param l the link @param p the parsed packet @return TPP_LINK_OK
 */
int32_t tpp_link_rx_data(tpp_link *l, const tpp_link_pkt *p);

#if TPP_LINK_SECURITY
/**
 * A SEALED packet of n bytes at a required side (type 3, after the CRC and the size
 * check): the checks 1 to 8 of spec.md section 3.7 (rx_sealed.c). 1 when the packet is
 * opened: *inner and *inner_len are the inner packet, which the caller parses (check 9)
 * and processes as a plain one without the PLAIN rule. 0 when it was dropped and counted.
 * @param l the link @param unit the SEALED packet @param n the bytes at unit @param inner
 * receives the inner packet @param inner_len receives its length @return 1 when opened, 0
 * when dropped
 */
int tpp_link_rx_sealed(tpp_link *l, const uint8_t *unit, uint32_t n,
                       const uint8_t **inner, uint32_t *inner_len);
#endif

/** A parsed ACK packet: absent channel (drop NO_CHANNEL), then tpp_link_chtx_on_ack and
 * the report of a finished message (report.h). @param l the link @param p the parsed
 * packet @return TPP_LINK_OK */
int32_t tpp_link_rx_ack(tpp_link *l, const tpp_link_pkt *p);

/**
 * After every entry point: acts on a pending loss request (tpp_link_session_lose) when a
 * session exists. CAN_SEND is raised by tpp_link_msg_tx_done (messages.h) at the moment a
 * slot or channel position is freed, not here.
 * @param l the link @return TPP_LINK_OK
 */
int32_t tpp_link_rx_settle(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_RECEIVE_H_ */
