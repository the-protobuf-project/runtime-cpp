// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/include/tpp/updates/service.h
 * The service glue of the updates capability: the generated device-side service
 * tpp.updates.v1.Updates on a Link, over the device core (core.h). It serves the six
 * unary calls, the client stream UploadImage (the credit of the stream follows the flash
 * write: an item is consumed when its chunk was written), the server stream
 * ReplayUpdateAttempts, and publishes the two topics (progress, event). The header names
 * no type of Link: the hub and the link are passed as they are. The glue needs the
 * generated files and nanopb (docs/updates.md); the core does not. The glue is compiled
 * against the generated files of the application's run (tpp_updates_service in
 * updates/updates.bzl): with a product service on the same link both services are
 * generated in one run and the glue uses that run's table and ids. Everything is called
 * from one thread of control, as the core and the link.
 * @ingroup updates_api */
#ifndef TPP_UPDATES_SERVICE_H_
#define TPP_UPDATES_SERVICE_H_

#include <stdint.h>

#include "tpp/updates/core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A hub of Link services (tpp/link_hub.h): only a pointer to it is used here, so this
 * header needs no Link header. */
struct tpp_link_hub;
/** A link (tpp/link.h): only a pointer to it is used here. */
struct tpp_link;

/** The glue; its content is private and sits in the memory that the application gives. */
typedef struct tpp_updates_service tpp_updates_service;

/** Bytes of memory that tpp_updates_attach needs, aligned to TPP_UPDATES_ALIGN. @return
 * the bytes */
uint32_t tpp_updates_service_size(void);
/**
 * Before the link exists: puts the service on hub (the generated tpp_link_hub_node of the
 glue, then the one of Updates), so that tpp_link_hub_fill and tpp_link_hub_poll know it.
 * core is a started core (tpp_updates_start has run); stream_window is the stream_window
 of the link configuration, which must not be above the staging_count of the core
 * (transfer.md section 3). The link needs TPP_UPDATES_SERVICE_CHANNELS channels,
 max_message of the generated table and a stream_window of at least 1. INVALID_ARGUMENT
 for a
 * NULL, a short or misaligned memory, a stream_window of 0 or above staging_count, a core
 that is not started, a frozen hub, a hub that already holds another table than the one
 the glue
 * was built for (the table of the application's run: a service of the updates-only run on
 the hub of a combined application, or the other way round); else the code of the hub.
 @param hub the hub of the link @param memory the caller memory, aligned to
 TPP_UPDATES_ALIGN @param memory_len its bytes @param core a started core
 @param stream_window the stream_window of the link configuration @param out receives the
 service
 @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_attach(struct tpp_link_hub *hub, void *memory, uint32_t memory_len,
                           tpp_updates *core, uint32_t stream_window,
                           tpp_updates_service **out);
/** After the link is connected: gives the link and the codecs to the service and
 * registers the handlers. INVALID_ARGUMENT for a NULL or a service that is already in
 * use. @param s the service @param link the connected link @return TPP_UPDATES_OK, or an
 * error code as above */
int32_t tpp_updates_use(tpp_updates_service *s, struct tpp_link *link);
/**
 * One turn of the device: one step of the core (tpp_updates_poll), the chunks it has
 written given back to the link as credit, the end of an upload answered, the topics
 * published. Call it in the loop of the application with the link's step and
 tpp_link_hub_poll. *wake_ms is the time (now_ms scale) at which it wants to run again: 0
 at once,
 * UINT64_MAX never. OK, or INVALID_ARGUMENT for a NULL.
 @param s the service @param now_ms the time now, in ms @param wake_ms receives the time
 to run again @return TPP_UPDATES_OK, or an error code as above */
int32_t tpp_updates_service_turn(tpp_updates_service *s, uint64_t now_ms,
                                 uint64_t *wake_ms);

/** The channels the service uses in the updates-only run: control 1, transfer 2, history
 * 3, so a link needs one more than the highest (4 with the channel 0 of Link). With a
 * product service in the same run the channels are the product's choice (the starter's
 * run uses 4 to 6): a link needs LINK_TABLE_CHANNELS_NEEDED of the application's own
 * table. */
#define TPP_UPDATES_SERVICE_CHANNELS 4u

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_SERVICE_H_ */
