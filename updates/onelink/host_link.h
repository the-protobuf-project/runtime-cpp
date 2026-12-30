// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/host_link.h The link of updates_onelink_host (host_main.c): its
 * memory, the set-up of the updates host and the Thermometer on a Link over UDP, and the
 * steps of the link until a condition holds. @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_HOST_LINK_H_
#define TPP_UPDATES_ONELINK_HOST_LINK_H_

#include <stdint.h>

#include "thermo_host.h"
#include "tpp/link.h"
#include "tpp/updates/run.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Attaches the updates host and the Thermometer, connects the link from 127.0.0.1:port
 * to 127.0.0.1:device and gives it to both, with on_item for the items of the replay.
 * @param port the port of the host @param device the port of the device @param on_item
 * the hook of the replay's items @param host the updates host @return 0, 4 for a port
 * that is taken (said on stdout), else 1 */
int host_link_open(uint32_t port, uint32_t device, thermo_item_hook on_item,
                   tpp_updates_host **host);
/** Steps the link until done() holds or ms have passed. @param done the condition
 * @param ms the most time @return what done() gives at the end */
int host_link_until(int (*done)(void), uint32_t ms);
/** True when the host's link has an open session. @return 1 when it is open, else 0 */
int host_link_is_open(void);
/** True when the device answered the host's ConfigureReporting. @return 1 when it
 * answered, else 0 */
int host_link_configured(void);
/** True when the device answered the host's ReplayReadings. @return 1 when it answered,
 * else 0 */
int host_link_replayed(void);
/** The host side of the Thermometer. @return it, once host_link_open has attached it */
thermo_host *host_link_thermo(void);
/** The Link of the host's connection. @return the link */
tpp_link *host_link_link(void);
/** Closes the host's connection. */
void host_link_close(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_ONELINK_HOST_LINK_H_ */
