/* tpp_bt_post: what a stack's callbacks call; see port.h. */
#include <string.h>

#include "link/drivers/bluetooth/binding.h"

_Static_assert(__GCC_ATOMIC_INT_LOCK_FREE == 2 && sizeof(uint32_t) == sizeof(int), "the flags of the sink are lock-free 32-bit words");

/* The latest generation is stored as 0x100 | generation, so that 0 means "no connection yet". */
#define VALID 0x100u

uint32_t tpp_bt_sink_max_unit(const tpp_bt_sink *sink) {
    return sink == NULL ? 0u : sink->cap;
}

int32_t tpp_bt_post(tpp_bt_sink *sink, uint8_t kind, uint8_t generation, int32_t value, const uint8_t *bytes, uint16_t len) {
    if (sink == NULL || kind < TPP_BT_CONNECTED || kind > TPP_BT_NOTIFIED || (len != 0u && bytes == NULL)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (kind == TPP_BT_CONNECTED) {
        __atomic_store_n(&sink->latest, VALID | generation, __ATOMIC_RELEASE);
    } else if (__atomic_load_n(&sink->latest, __ATOMIC_ACQUIRE) != (VALID | generation)) {
        return TPP_LINK_OK; /* a record of an old connection (or of none): dropped */
    }
    int32_t rc = TPP_LINK_E_WOULD_BLOCK;
    if (__atomic_load_n(&sink->lost, __ATOMIC_ACQUIRE) == 0u) { /* after a refusal nothing is queued until the binding has seen it */
        uint8_t buf[TPP_BT_HEAD + TPP_BT_PORT_MAX_UNIT];
        const tpp_bt_record r = {kind, generation, len, value};
        const uint32_t kept = len < sink->cap ? len : sink->cap;
        memcpy(buf, &r, sizeof r);
        if (kept != 0u) {
            memcpy(buf + TPP_BT_HEAD, bytes, kept);
        }
        rc = tpp_link_handover_put(&sink->queue, buf, TPP_BT_HEAD + kept);
        if (rc == TPP_LINK_E_WOULD_BLOCK) {
            __atomic_store_n(&sink->lost, 1u, __ATOMIC_RELEASE);
        }
    }
#ifdef TPP_BT_PORT_IN_ISR
    tpp_os_signal_wake_from_isr(&sink->signal);
#else
    tpp_os_signal_wake(&sink->signal);
#endif
    return rc;
}
