// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/device.h The device of the starter: the Thermometer
   service of acme.thermo.v1 as a program that has no idea what it runs on. It keeps a
   ring of the last 60 readings, publishes one every interval, serves ConfigureReporting
   and serves ReplayReadings from the ring. It calls no platform function: the clock, the
   temperature and what it says come in through device_config, and the link (UDP,
   Bluetooth, a wire in memory) is made by the caller before device_start.
   @ingroup link_examples */
#ifndef STARTER_DEVICE_H
#define STARTER_DEVICE_H
#include <stdint.h>

#include "acme/thermo/v1/thermo.service.h"
#include "link/drivers/conn/conn.h"

/** How many readings the ring keeps, and the most that a replay may ask for (the bound of
 * ReplayReadingsRequest.count in the proto). */
#define DEVICE_RING 60u
/** The shortest interval between two readings, in milliseconds (the lower bound of
 * ConfigureReportingRequest.interval; a shorter one is refused with INVALID_ARGUMENT,
 * never raised to this). */
#define DEVICE_MIN_INTERVAL_MS 100u
/** The longest interval, in milliseconds (the upper bound of
 * ConfigureReportingRequest.interval); a longer one is refused with INVALID_ARGUMENT. */
#define DEVICE_MAX_INTERVAL_MS 60000u
/** The interval at the start, in milliseconds. */
#define DEVICE_DEFAULT_INTERVAL_MS 500u
/** The packet and unit size of the link, for the transport options (244 is what a
 * Bluetooth link carries). */
#define DEVICE_UNIT 244u

/** The kinds of device_note. */
enum {
    /// a reading went out: a is its number (from 0), b its value
    DEVICE_NOTE_PUBLISHED = 1,
    /// ConfigureReporting served: a is the interval asked for in ms, b the one in use
    /// (the same: the device never changes a value)
    DEVICE_NOTE_CONFIGURED,
    /// ConfigureReporting answered INVALID_ARGUMENT: a is the interval asked for in ms
    DEVICE_NOTE_CONFIGURE_REFUSED,
    /// ReplayReadings accepted: a is the count asked for, b the number of readings that
    /// will be sent
    DEVICE_NOTE_REPLAY_STARTED,
    /// ReplayReadings answered INVALID_ARGUMENT: a is the count asked for
    DEVICE_NOTE_REPLAY_REFUSED,
    /// every reading was sent and the call ended with OK: a is the number of readings
    DEVICE_NOTE_REPLAY_FINISHED,
    DEVICE_NOTE_REPLAY_ENDED /**< the ended step ran, the call ended without the device: a
                                is the status (TPP_LINK_STATUS_*) */
};

/** Something the device did, for the application to print or count. */
typedef struct device_note {
    uint32_t kind; /* DEVICE_NOTE_* */
    int64_t a, b;  /* what the kind says */
} device_note;

/** What the platform gives the device. now_ms and temperature are required; the two
 * others may be NULL. user is passed to all four. */
typedef struct device_config {
    void *user;
    uint64_t (*now_ms)(void *user);     /* the clock, in milliseconds, never going back */
    int32_t (*temperature)(void *user); /* the temperature now, in hundredths of a degree
                                           Celsius (see ramp.h) */
    void (*on_note)(void *user, const device_note *n); /* what the device does, or NULL */
    void (*on_event)(void *user,
                     const tpp_link_event *e); /* the application's own events through the
                                                  hub, after the service's, or NULL */
} device_config;

/** The device: caller storage (static, no heap), zero before device_setup. Its fields are
 * private. */
typedef struct device {
    tpp_link_hub hub;
    thermo_link svc;
    device_config cfg;
    tpp_link_conn *conn;
    acme_thermo_v1_Reading
        ring[DEVICE_RING];       /* the reading number n is ring[n % DEVICE_RING] */
    uint32_t total, interval_ms; /* readings taken so far, the interval in use */
    uint64_t started_ms,
        next_ms; /* the clock at setup, and when the next reading is due */
    int unsent;  /* the newest reading was not published yet */
    struct {
        thermo_link_call_ctx
            cx; /* the call being served: a handler may copy its context */
        acme_thermo_v1_Reading
            items[DEVICE_RING]; /* the readings of the replay, copied when it started, so
                                   that the ring may go on */
        uint32_t at, end;
        int active;
    } replay;
} device;

/**
 * Before the link exists: zeroes d, puts the service in the hub, and writes into link_cfg
 * everything the device needs to know of the link: the numbers of the table, the sizes,
 * the callbacks of the hub. The caller may change a field of link_cfg before the connect
 * (the limits are the device's, the transport's are its own). TPP_LINK_OK, or the code of
 * the hub or the service.
 */
int32_t device_setup(device *d, const device_config *cfg, tpp_link_config *link_cfg);

/** After the connect of conn (any transport): gives the service the link and the codecs
 * and serves ConfigureReporting and ReplayReadings. TPP_LINK_OK or a code of the service.
 */
int32_t device_start(device *d, tpp_link_conn *conn);

/**
 * One turn of the loop: steps the link, polls the service and steps again while it did
 * something, takes and publishes the reading that is due, sends what it can of a replay,
 * and steps a last time. *wake_ms is when to come back (give it to tpp_link_conn_wait).
 * TPP_LINK_OK, or the first error of the link.
 */
int32_t device_turn(device *d, uint64_t *wake_ms);
#endif
