// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/post.c tpp_bt_post: what a stack's callbacks call; see
 * port.h. @ingroup link_bluetooth */
#include <stddef.h>

#include "link/drivers/bluetooth/binding.h"
#include "link/drivers/shared/word.h" /* the flags of the sink are shared words: atomic where the CPU has them, else in the critical section of critical.h */

/** The latest generation is stored as 0x100 | generation, so that 0 means "no connection
 * yet". */
#define VALID 0x100u

uint32_t tpp_bt_sink_max_unit(const tpp_bt_sink *sink) {
    return sink == NULL ? 0u : sink->cap;
}

int32_t tpp_bt_post(tpp_bt_sink *sink, uint8_t kind, uint8_t generation, int32_t value,
                    const uint8_t *bytes, uint16_t len) {
    if (sink == NULL || kind < TPP_BT_CONNECTED || kind > TPP_BT_NOTIFIED ||
        (len != 0u && bytes == NULL)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (kind == TPP_BT_CONNECTED) {
        tpp_link_word_store(&sink->latest, VALID | generation);
    } else if (tpp_link_word_load(&sink->latest) != (VALID | generation)) {
        return TPP_LINK_OK; /* a record of an old connection (or of none): dropped */
    }
    int32_t rc = TPP_LINK_E_WOULD_BLOCK;
    if (tpp_link_word_load(&sink->lost) ==
        0u) { /* after a refusal nothing is queued until the binding has seen it */
        const tpp_bt_record r = {kind, generation, len, value};
        const uint32_t kept =
            len < sink->cap
                ? len
                : sink->cap; /* the header and the kept bytes are copied into the slot one
                                after the other: no buffer here */
        rc = tpp_link_handover_put2(&sink->queue, &r, sizeof r, bytes, kept);
        if (rc == TPP_LINK_E_WOULD_BLOCK) {
            tpp_link_word_store(&sink->lost, 1u);
        }
    }
#ifdef TPP_BT_PORT_IN_ISR
    tpp_os_signal_wake_from_isr(&sink->signal);
#else
    tpp_os_signal_wake(&sink->signal);
#endif
    return rc;
}
