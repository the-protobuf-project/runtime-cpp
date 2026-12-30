// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/receive/report.h
 * What happens when a message of this side ends (spec.md sections 6.3, 6.4 and 7.5): the
 * final ACK (or a loss) is routed to the owner of the message, then CAN_SEND is raised
 * when something became free. The link_io layer owns it: it calls the session and the
 * data modules.
 * @ingroup link_receive */
#ifndef TPP_LINK_CORE_REPORT_H_
#define TPP_LINK_CORE_REPORT_H_

#include <stdint.h>

#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Reports a message that ended with final ACK status done->status: channel 0 SETUP goes
 * to the session, PING to its call 0 result, the rest to the message layer; the
 * completion comes first, then CAN_SEND. @param l the link @param done the message that
 * ended @return the result of tpp_link_chtx_notify */
int32_t tpp_link_tx_report(tpp_link *l, const tpp_link_tx_done *done);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_REPORT_H_ */
