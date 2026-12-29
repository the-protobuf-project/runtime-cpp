// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/services_cross/src/host_run.h The loop of the C host of the cross test, the same for every case: arguments, the link over UDP on 127.0.0.1, the hub, the transcript and the script. @ingroup link_tests */
#ifndef HOST_RUN_H
#define HOST_RUN_H
#include <stdint.h>

#include "link/platforms/os/os.h"
#include "tpp/link_hub.h"

/** What differs between the cases: the table of the generated files, the services of the host and the script that uses them. */
typedef struct host_run_case {
    const char *name;                        /**< the case, as the plugin's tests/cases names it */
    const tpp_link_table *table;             /**< link_table of the generated table unit */
    uint32_t channels, max_message;          /**< LINK_TABLE_CHANNELS_NEEDED and LINK_TABLE_MAX_MESSAGE */
    int32_t (*attach)(tpp_link_hub *hub);    /**< attaches every service, before the link exists */
    int32_t (*use)(tpp_link *link);          /**< gives every service the link and its codecs and subscribes to its topics */
    int (*script)(uint64_t now_ms);          /**< one step of the calls of the host, once the session is open: non-zero when it is over */
} host_run_case;

/** Runs the host: host LOCAL_PORT PEER_PORT. Returns the exit code of the program (0 ok, 1 a check failed, 2 usage, 3 timeout, 4 port taken). */
int host_run(const host_run_case *c, int argc, char **argv);

/** Says that a reply or a message of the device is not what the script wants, and why (printf form). The run ends with exit code 1. */
void host_run_mismatch(const char *format, ...) __attribute__((format(printf, 1, 2)));

/** Sets the time between two polls of the services, in ms (0: every turn). A long one makes a slow consumer: the credit of a stream returns late. */
void host_run_poll_every(uint32_t ms);
#endif
