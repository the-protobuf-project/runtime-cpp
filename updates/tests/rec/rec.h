// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/tests/rec/rec.h The recorder of the port calls: it puts itself between the core and the six tables of the platform and writes down every call (which function, its two main arguments) into a hash and a
   list, then calls the real table. Two runs that make the same calls to the platform in the same order give the same hash. One recorder at a time (the tables carry no state of the
   caller's). Not shipped. @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_REC_H_
#define TPP_UPDATES_TESTS_REC_H_

#include <stdint.h>

#include "tpp/updates/core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The calls that are kept in the list, from the first. */
#define REC_KEPT 8192u

/** What was recorded. */
typedef struct rec_log {
    uint64_t hash;                 /**< a hash over all the calls, in order */
    uint32_t count;                /**< calls in all */
    uint32_t kept[REC_KEPT];       /**< the first calls: function (8 bits), first argument (24 bits) */
} rec_log;

/** Starts a recording into log; the log must live as long as the core runs. */
void rec_start(rec_log *log);
/** Replaces the six tables of c with the recording ones; the real ones are called through them. Call it for every configuration of a run (a restart makes a new one). */
void rec_wrap(tpp_updates_config *c);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_REC_H_ */
