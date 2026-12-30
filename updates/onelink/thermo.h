// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/thermo.h The device side of the Thermometer of acme.thermo.v1
   for the one-link test and the device program: a ring of 60 synthetic readings (2000 to
   2059 hundredths of a degree), the call ConfigureReporting, the topic PublishReading and
   the server stream ReplayReadings. The header names no generated type, so a file that
   holds the host side may include it too. A replay can be held by a gate (thermo_gate):
   the test and the program use it to keep the stream open while an update runs. Not
   shipped. @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_THERMO_H_
#define TPP_UPDATES_ONELINK_THERMO_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link_hub.h"
#include "tpp/updates/core.h"

/** The Thermometer of the device; its content is private and sits in the memory that the
 * caller gives. */
typedef struct thermo thermo;

/** The readings that the device holds, and the most that a replay may ask for. */
#define THERMO_HELD 60u
/** The value of the oldest reading in hundredths of a degree; reading n is THERMO_BASE +
 * n. */
#define THERMO_BASE 2000

/** How many items of a replay of count items may be sent now (0 holds it, count lets it
 * all go); asked at every turn. */
typedef uint32_t (*thermo_gate)(void *user, uint32_t count);

/** The gate that ties a replay to an update: the replay is held until the core's attempt
 * is DOWNLOADING, then item k of count is let go when the offset has passed k/(count+1)
 * of the image, and all of it once the download is over. user is a thermo_update_gate. So
 * the stream is open while the image is uploaded, and the last item comes before the last
 * chunk. @param user a thermo_update_gate @param count the items of the replay @return
 * how many items may be sent now */
uint32_t thermo_gate_update(void *user, uint32_t count);

/** What thermo_gate_update needs: the core to read (set by the caller) and what it has
 * seen (zero at the start). */
typedef struct thermo_update_gate {
    tpp_updates *core; /**< the device core of the update */
    uint32_t started;  /**< the attempt has been DOWNLOADING */
} thermo_update_gate;

/** Bytes of memory that thermo_attach needs, aligned to 8. @return the bytes */
uint32_t thermo_size(void);
/** Before the link exists: puts the Thermometer on hub. gate may be NULL (no hold).
 * INVALID_ARGUMENT for a NULL or a short memory, else the code of the hub. @param hub the
 * hub @param memory the memory, aligned to 8 @param len its length @param gate the gate
 * of a replay, or NULL @param gate_user given to the gate @param out the Thermometer
 * @return TPP_LINK_OK, INVALID_ARGUMENT or the code of the hub */
int32_t thermo_attach(tpp_link_hub *hub, void *memory, uint32_t len, thermo_gate gate,
                      void *gate_user, thermo **out);
/** After the connect: gives the link and the codecs and serves ConfigureReporting and
 * ReplayReadings. @param t the Thermometer @param link the link @return TPP_LINK_OK, or
 * the first error */
int32_t thermo_use(thermo *t, tpp_link *link);
/** One turn: sends the items of the open replay that the gate allows and ends the call
 * when the last one is out. Call it in the loop of the device. @param t the Thermometer
 * @param now_ms the clock */
void thermo_turn(thermo *t, uint64_t now_ms);
/** Publishes the next reading of the ring (the topic PublishReading). @param t the
 * Thermometer @param now_ms the clock @return the code of the link */
int32_t thermo_publish(thermo *t, uint64_t now_ms);
/** The replays that ended with OK and the items sent in all. @param t the Thermometer
 * @param replays the replays @param items the items */
void thermo_counts(const thermo *t, uint32_t *replays, uint32_t *items);

#endif /* TPP_UPDATES_ONELINK_THERMO_H_ */
