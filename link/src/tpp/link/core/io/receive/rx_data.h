// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/rx_data.h
 * Internal to the receive pipeline (rx_data.c, rx_admit.c): the admission checks of
 * spec.md section 5.4 that belong to the channel layer. Nothing outside these two files
 * includes it.
 * @ingroup link_receive */
#ifndef TPP_LINK_CORE_RX_DATA_H_
#define TPP_LINK_CORE_RX_DATA_H_

#include <stdint.h>

#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Result of tpp_link_rx_precheck: the packet may go on; it is refused with the final ACK
 * status in *status; or it is dropped silently. */
enum {
    TPP_LINK_ADM_PASS = 0,   /**< the packet may go on */
    TPP_LINK_ADM_REFUSE = 1, /**< refused with the final ACK status in *status */
    TPP_LINK_ADM_DROP = 2    /**< dropped silently */
};

/** True when a DATA packet breaks the ACKREQ column of spec.md section 5.4 step 2
 * (counted PROTOCOL by the caller). @param l the link @param p the parsed packet @return
 * 1 when it breaks the rule, else 0 */
int tpp_link_rx_protocol(const tpp_link *l, const tpp_link_pkt *p);

/**
 * Steps 3 to 6 of section 5.4 for a whole message or a first fragment, in order: state
 * (channels 1..15 need receive-ready: NOT_OPEN), kind or opcode and a second SETUP
 * (UNSUPPORTED), header (MALFORMED; channels 1..15 only, h is filled, channel 0 gets
 * h->kind = the opcode and h->size = 0), and a first fragment that carries more than
 * total_len (BAD_FRAGMENT, counted, a silent drop that touches no sequence state).
 * Returns a TPP_LINK_ADM_* value.
 * @param l the link @param p the parsed packet @param h receives the message header
 * @param status receives the final ACK status of a refusal @return a TPP_LINK_ADM_* value
 */
int tpp_link_rx_precheck(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h,
                         uint32_t *status);

/** Steps 7 and 8: the size (TOO_LARGE above 64 on channel 0, else above max_message),
 * then the id and the call entry (messages.h). @param l the link @param p the parsed
 * packet @param h the message header @param status receives the final ACK status @return
 * a TPP_LINK_ADM_* value */
int tpp_link_rx_admit(tpp_link *l, const tpp_link_pkt *p, tpp_link_msg_head *h,
                      uint32_t *status);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_RX_DATA_H_ */
