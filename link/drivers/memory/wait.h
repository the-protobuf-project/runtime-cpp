// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/wait.h
 * Internal to the memory driver: what its slot holds, and the hooks that a conn gets when
 * the application gave a signal (wait.c). Only for connect.c, wait.c and tests.
 * @ingroup link_memory */
#ifndef TPP_LINK_MEMORY_WAIT_H_
#define TPP_LINK_MEMORY_WAIT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/pair.h"
#include "link/platforms/os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the slot of a memory conn holds: the wire, the end, and the application's signal
 * (NULL: no wait and no wake). */
typedef struct tpp_memory_state {
    tpp_host_pair *pair; /**< the wire */
    uint32_t end;        /**< this end of the pair: 0 or 1 */
    tpp_os_signal *wake; /**< the application's signal, or NULL for no wait and no wake */
} tpp_memory_state;

TPP_LINK_STATIC_ASSERT(sizeof(tpp_memory_state) <= TPP_LINK_CONN_SLOT_BYTES,
                       "the state of the memory driver fits the slot of a conn");

/** The hooks of a memory conn with a signal: wait sleeps on the signal until its time or
 * a wake, wake wakes it (any task or interrupt). No events. */
extern const tpp_link_conn_hooks tpp_memory_hooks;

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_MEMORY_WAIT_H_ */
