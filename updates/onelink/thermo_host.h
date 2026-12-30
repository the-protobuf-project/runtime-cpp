// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/thermo_host.h The host side of the Thermometer of acme.thermo.v1
   for the one-link test and the host program: the calls ConfigureReporting and
   ReplayReadings that are started and then watched, and the topic PublishReading that is
   counted. The header names no generated type, so a file that holds the device side may
   include it too. Not shipped. @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_THERMO_HOST_H_
#define TPP_UPDATES_ONELINK_THERMO_HOST_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link_hub.h"

/** The host side of the Thermometer; its content is private and sits in the memory that
 * the caller gives. */
typedef struct thermo_host thermo_host;

/** What the host has seen. Status is the google.rpc code of a finished call, -1 while it
 * has not finished. */
typedef struct thermo_seen {
    uint32_t readings; /**< messages of the topic PublishReading */
                       /** @{ */ uint32_t items, ordered; /**< items of the replay taken; 1 while each was the next value of the device's ring */ /** @} */
    /** @{ */ int32_t first, last;
    /**< the values of the first and of the latest item */ /** @} */
    /** @{ */ int32_t replay_status, configure_status;
    /**< how the replay and ConfigureReporting ended (-1: not yet) */ /** @} */
    uint32_t interval_ms; /**< the interval in the answer of ConfigureReporting */
} thermo_seen;

/** Called with the number of an item (from 1) when the replay has taken it; may be NULL.
 */
typedef void (*thermo_item_hook)(void *user, uint32_t item);

/** Bytes of memory that thermo_host_attach needs, aligned to 8. @return the bytes */
uint32_t thermo_host_size(void);
/** Before the link exists: puts the Thermometer on hub. INVALID_ARGUMENT for a NULL or a
 * short memory, else the code of the hub. @param hub the hub @param memory the memory,
 * aligned to 8 @param len its length @param out the host side @return TPP_LINK_OK,
 * INVALID_ARGUMENT or the code of the hub */
int32_t thermo_host_attach(tpp_link_hub *hub, void *memory, uint32_t len,
                           thermo_host **out);
/** After the connect: gives the link and the codecs and takes the topic. hook (may be
 * NULL) is called for each item of a replay. @param h the host side @param link the link
 * @param hook the hook, or NULL @param hook_user given to the hook @return TPP_LINK_OK,
 * or the first error */
int32_t thermo_host_use(thermo_host *h, tpp_link *link, thermo_item_hook hook,
                        void *hook_user);
/** Starts ConfigureReporting(interval_ms); the answer is in thermo_host_seen. @param h
 * the host side @param interval_ms the interval to ask for @param now_ms the clock
 * @return the code of the link (WOULD_BLOCK: ask again) */
int32_t thermo_host_configure(thermo_host *h, uint32_t interval_ms, uint64_t now_ms);
/** Starts ReplayReadings(count) with the default deadline; the items and the end are in
 * thermo_host_seen. @param h the host side @param count the readings to ask for
 * @param now_ms the clock @return the code of the link */
int32_t thermo_host_replay(thermo_host *h, int32_t count, uint64_t now_ms);
/** What has been seen so far. @param h the host side @return a copy of it */
thermo_seen thermo_host_seen_get(const thermo_host *h);

#endif /* TPP_UPDATES_ONELINK_THERMO_HOST_H_ */
