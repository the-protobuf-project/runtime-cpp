// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/onelink/rig.h The rig of the one-link tests: the fake device and its core (scen.h), the device on one Link with the Thermometer and the updates service glue, the host on another Link with
   the Thermometer host side and the updates host, and a wire in memory between them. The clock is virtual and moves in ol_step. Not shipped. @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_RIG_H_
#define TPP_UPDATES_ONELINK_RIG_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/pair.h"
#include "thermo.h"
#include "thermo_host.h"
#include "tpp/link_hub.h"
#include "tpp/updates/host.h"
#include "tpp/updates/service.h"
#include "updates/tests/scen/scen.h"

/** The largest unit of the wire, in bytes. */
#define OL_UNIT 244u

/** The rig. */
typedef struct ol_rig {
    scen s;                                  /**< the fake device and the core */
    tpp_host_pair pair;
    _Alignas(8) uint8_t qab[TPP_HOST_QUEUE_MEM(16, OL_UNIT)], qba[TPP_HOST_QUEUE_MEM(16, OL_UNIT)];
    tpp_link_hub dev_hub, host_hub;
    tpp_link_conn dev_conn, host_conn;
    _Alignas(8) uint8_t dev_mem[16384], host_mem[16384], svc_mem[16384], host_svc_mem[16384], thermo_mem[2048], thermo_host_mem[2048];
    tpp_updates_service *svc;                /**< the updates glue of the device */
    tpp_updates_host *hs;                    /**< the updates host */
    thermo *th;                              /**< the Thermometer of the device */
    thermo_host *thh;                        /**< the Thermometer of the host */
    thermo_update_gate gate;                 /**< the gate of the replay: held until the update downloads */
    uint64_t now;                            /**< the virtual clock in milliseconds */
    uint32_t channels;                       /**< the channels the links are made with (0: those of the table) */
    uint32_t hold;                           /**< the Thermometer's replay is tied to the update */
    uint32_t off;                            /**< the device is off (the core asked for a restart) */
    uint64_t back_at;                        /**< when the device is back */
} ol_rig;

/** Builds the fake device with an image of image_size bytes, both links and all four services. hold_replay 1 ties ReplayReadings to the update (thermo_gate_update). 0, or a negative number that names the step. */
int ol_open(ol_rig *r, uint32_t image_size, int hold_replay, thermo_item_hook hook);
/** Frees the flash and closes both links. */
void ol_close(ol_rig *r);
/** The io step of the updates host: one round of both ends and the clock. */
int32_t ol_step(void *user, uint64_t *now_ms);
/** The io of the updates host for this rig. */
tpp_updates_host_io ol_io(ol_rig *r);
/** Steps until the host's link is open; false after ms. */
int ol_wait_open(ol_rig *r, uint32_t ms);

#endif /* TPP_UPDATES_ONELINK_RIG_H_ */
