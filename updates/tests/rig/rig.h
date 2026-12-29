// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/rig/rig.h The rig of the host and device tests: the fake device and its core (scen.h), the device service glue on a Link, the host on another Link, and a wire in memory between them with
   a seeded bad link on each direction and a blackout that drops every unit of a direction for a time. The clock is virtual and moves in rig_step. Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_RIG_H_
#define TPP_UPDATES_TESTS_RIG_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/pair.h"
#include "link/tests/badlink/badlink.h"
#include "tpp/link_hub.h"
#include "tpp/updates/host.h"
#include "tpp/updates/service.h"
#include "updates/tests/scen/scen.h"

/** The largest unit of the wire, in bytes. */
#define RIG_UNIT 244u
/** The memory of each link, in bytes. */
#define RIG_LINK_MEM 16384u
/** The slots of the bad link of each end. */
#define RIG_SLOTS 8u

/** One end: the hub, the conn, the wire and the faults of the direction that this end sends. */
typedef struct rig_end {
    tpp_link_hub hub;
    tpp_link_conn conn;
    tpp_link_transport_ops pair_ops, bad_ops;
    tpp_host_bad bad;
    tpp_host_bad_slot slots[RIG_SLOTS];
    uint8_t slot_data[RIG_SLOTS * RIG_UNIT];
    uint64_t blackout_until;  /**< every unit sent before this time is dropped */
    uint64_t sent, dropped;   /**< units given to the wire, units that the blackout took */
    uint32_t nonce, alive;    /**< the next nonce; this end runs (a device that is off sends nothing and loses what it is sent) */
    const uint64_t *clock;    /**< the time of the rig */
    _Alignas(8) uint8_t mem[RIG_LINK_MEM];
} rig_end;

/** The rig. */
typedef struct rig {
    scen s;                               /**< the fake device and the core */
    tpp_host_pair pair;
    _Alignas(8) uint8_t qab[TPP_HOST_QUEUE_MEM(16, RIG_UNIT)], qba[TPP_HOST_QUEUE_MEM(16, RIG_UNIT)];
    rig_end dev, host;                    /**< the device end (pair end 0) and the host end (pair end 1) */
    tpp_updates_service *svc;
    tpp_updates_host *hs;
    _Alignas(8) uint8_t svc_mem[16384], host_mem[16384];
    uint64_t now;
    uint32_t stream_window, ok, unit;     /**< the stream window of the links, the rig is built, the unit of the wire in use (at most RIG_UNIT) */
    uint32_t fault_call, fault_end, fault_ms;  /**< from the call number fault_call of the host on (0: none), the end whose units are dropped (0 device: a lost reply, 1 host: a lost request), for fault_ms */
    uint32_t cut_after, cut_end;          /**< the session is cut when this end has sent cut_after units (0: never) */
    uint32_t core_period;                 /**< 0, or the milliseconds between two turns of the core (a flash that takes that long for a write) */
    uint64_t next_core;                   /**< when the core runs next */
    uint64_t restart_at;                  /**< when an off device comes back (0: not off for a restart) */
    uint32_t restart_reason;              /**< the reason of that restart */
} rig;

/** Builds the scenario (scen_setup), starts the core, the wire (units of unit bytes, 64 to RIG_UNIT), both links and both services. 0, or a negative number that names the step. */
int rig_open(rig *r, uint32_t profile, uint32_t erase_size, uint32_t image_size, uint32_t stream_window, uint32_t unit);
/** Stops both links and frees the flash. */
void rig_close(rig *r);
/** The host's io step: one round of both ends and the clock. */
int32_t rig_step(void *user, uint64_t *now_ms);
/** The io of the host for this rig. */
tpp_updates_host_io rig_io(rig *r);
/** Spoils what end (0 device, 1 host) sends: per mille drop, repeat, reorder, delay, corrupt, and the seed. */
int rig_spoil(rig *r, uint32_t end, const tpp_host_bad_rates *rates, uint64_t seed);
/** Drops every unit that end (0 device, 1 host) sends for the next ms milliseconds. */
void rig_blackout(rig *r, uint32_t end, uint32_t ms);
/** The device restarts (a new core over the same flash and the same fakes, a new hub, a new link and service on the same wire) for the reason of tpp_updates_reset. 0 or negative. */
int rig_device_restart(rig *r, uint32_t reason);
/** The device is off for ms: nothing is sent or received, then it restarts for reason. */
int rig_device_off(rig *r, uint32_t ms, uint32_t reason);
/** The transport of both ends is down and up again (a session lost; the cores keep their state). */
void rig_session_cut(rig *r);
/** Steps until the host's link is open; false after ms. */
int rig_wait_open(rig *r, uint32_t ms);

#endif /* TPP_UPDATES_TESTS_RIG_H_ */
