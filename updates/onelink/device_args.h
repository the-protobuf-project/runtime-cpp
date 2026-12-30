// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/device_args.h The command line of updates_onelink_device
 * (device_main.c): its options, read from the words of the command line.
 * @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_DEVICE_ARGS_H_
#define TPP_UPDATES_ONELINK_DEVICE_ARGS_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The options of the command line. */
typedef struct device_args {
    /** @{ */ uint32_t port, peer, slot, seconds, healthy_ms, trial_ms, profile, health,
        gate;
    /**< --port, --peer, --image-slot-size, --seconds, --healthy-ms, --trial-timeout-ms,
     * --profile, --health failed, --replay-gate update */ /** @} */
    const char *state; /**< --state, the state file */
} device_args;

/** Reads the command line into a; the options that are required must be there.
 * @param argc the count of the words @param argv the words @param a the options @return 1
 * when they are valid, 0 when an option is unknown, its value is not valid or a required
 * one is missing */
int device_args_parse(int argc, char **argv, device_args *a);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_ONELINK_DEVICE_ARGS_H_ */
