// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/wait.c The wait and the wake of the memory driver (api.md
 * section 7.2); see wait.h. The only file of the driver that needs an OS port.
 * @ingroup link_memory */
#include "link/drivers/memory/wait.h"

#include <stddef.h>

/** Sleeps on the signal until until_ms or a wake; a wake that came before is kept and
   ends this at once. OK, also when early; an error of the signal (never initialised, not
   the task that owns it) as the OS port gives it. UNSUPPORTED without a signal.
   @param state the conn's slot @param until_ms the latest time to return, in ms @return
   TPP_LINK_OK, or an error code as above */
static int32_t wait_slot(void *state, uint64_t until_ms) {
    const tpp_memory_state *s = (const tpp_memory_state *)state;
    if (s->wake == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    const int32_t rc = tpp_os_signal_wait(s->wake, until_ms);
    return rc < 0 ? rc : TPP_LINK_OK;
}

/** Wakes the signal: one call of the OS port, valid in a task and in an interrupt
 * handler. UNSUPPORTED without a signal. @param state the conn's slot @return
 * TPP_LINK_OK, or UNSUPPORTED */
static int32_t wake_slot(void *state) {
    const tpp_memory_state *s = (const tpp_memory_state *)state;
    if (s->wake == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    tpp_os_signal_wake(s->wake);
    return TPP_LINK_OK;
}

const tpp_link_conn_hooks tpp_memory_hooks = {
    sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, NULL, wait_slot, wake_slot};
