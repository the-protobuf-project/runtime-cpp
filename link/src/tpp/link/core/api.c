// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/api.c
 * Implemented public entry points: version, sizes, init, deinit and the three inspection
 * functions.
 * @ingroup link_core */
#include <stddef.h>

#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/security/sec.h"

uint32_t tpp_link_abi_version(void) {
    return TPP_LINK_ABI_VERSION;
}

uint32_t tpp_link_state_size(const tpp_link_config *cfg) {
    tpp_link_kept k;
    uint32_t mtu;
    if (tpp_link_cfg_check(cfg, &k, &mtu) != TPP_LINK_OK) {
        return 0u;
    }
    return tpp_link_cfg_block_size(&k);
}

uint32_t tpp_link_wire_unit_size(const tpp_link_config *cfg) {
    tpp_link_kept k;
    uint32_t mtu;
    if (tpp_link_cfg_check(cfg, &k, &mtu) != TPP_LINK_OK) {
        return 0u;
    }
    return tpp_link_cfg_wire_size(&k, mtu);
}

int32_t tpp_link_init(void *memory, uint32_t memory_len, const tpp_link_config *cfg,
                      tpp_link **out) {
    tpp_link_kept k;
    uint32_t mtu, need;
    int32_t rc;
    tpp_link *l;
    if (out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *out = NULL;
    rc = tpp_link_cfg_check(cfg, &k, &mtu);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (memory == NULL || ((uintptr_t)memory % (uintptr_t)TPP_LINK_ALIGN) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    need = tpp_link_cfg_block_size(&k);
    if (memory_len < need) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memset(memory, 0, need); /* every state value 0 means free or idle */
    l = (tpp_link *)memory;
    l->kept = k;
    l->session.mtu = (uint16_t)mtu;
    l->session.state = (uint8_t)TPP_LINK_STATE_CLOSED;
    l->session.tx_codec = -1;
    l->session.rx_codec = -1;
    l->session.next_call_id = 1u;
    *out = l;
    return TPP_LINK_OK;
}

int32_t tpp_link_deinit(tpp_link *l) {
    if (l == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if ((l->session.flags & TPP_LINK_SF_IN_CALLBACK) != 0u || tpp_link_is_dead(l)) {
        return TPP_LINK_E_BAD_STATE;
    }
#if TPP_LINK_SECURITY
    tpp_link_sec_clear(l, 0); /* the keys are wiped through the application's library
                                 before the block is the caller's again */
#endif
    memset(l, 0,
           tpp_link_cfg_block_size(
               &l->kept)); /* the memory is the caller's again; a stale pointer reads
                              CLOSED and every entry point refuses it */
    l->session.state = (uint8_t)TPP_LINK_STATE_DEAD;
    return TPP_LINK_OK;
}

uint32_t tpp_link_get_state(const tpp_link *l) {
    return (l == NULL || l->session.state == (uint8_t)TPP_LINK_STATE_DEAD)
               ? (uint32_t)TPP_LINK_STATE_CLOSED
               : (uint32_t)l->session.state;
}

uint64_t tpp_link_now_ms(const tpp_link *l) {
    if (l == NULL || tpp_link_is_dead(l)) {
        return 0u;
    }
    return ((uint64_t)l->session.now_hi << 32) |
           l->session.now_lo; /* the time that tpp_link_api_enter recorded for the entry
                                 point in progress */
}

/** Copies the first min(caller size, library size) bytes of the filled struct and stamps
 * the bytes written as its struct_size. @param out the caller's struct @param caller_size
 * the caller's struct_size @param filled the struct the library filled @param lib_size
 * the library's sizeof */
static void publish_out(void *out, uint32_t caller_size, void *filled,
                        uint32_t lib_size) {
    uint32_t n = caller_size < lib_size ? caller_size : lib_size;
    uint32_t *head = (uint32_t *)filled;
    head[0] = n;
    head[1] = TPP_LINK_ABI_VERSION;
    memcpy(out, filled, n);
}

int32_t tpp_link_get_peer_info(const tpp_link *l, tpp_link_peer_info *out) {
    tpp_link_peer_info p;
    int32_t rc;
    if (l == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_link_is_dead(l)) {
        return TPP_LINK_E_BAD_STATE;
    }
    rc = tpp_link_head_check(out->struct_size, out->abi_version,
                             (uint32_t)TPP_LINK_PEER_INFO_SIZE_1_0);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    memset(&p, 0, sizeof p);
    p.state = l->session.state;
    p.version = l->session.agreed_version;
    p.peer_max_packet = l->session.peer_max_packet;
    p.peer_max_message = l->session.peer_max_message;
    p.peer_frag_window = l->session.peer_frag_window;
    p.agreed_names = l->session.agreed_m;
    p.schemas_equal = (l->session.flags & TPP_LINK_SF_SCHEMA_OK) != 0u ? 1u : 0u;
    p.tx_codec = l->session.tx_codec;
    p.rx_codec = l->session.rx_codec;
    if (TPP_LINK_STREAMING) {
        p.stream_window = (uint32_t)l->session.peer_capabilities >>
                          4; /* 0 from the memset without streaming: the HELLO of the peer
                                is not read for it */
    }
    publish_out(out, out->struct_size, &p, TPP_LINK_SIZE(tpp_link_peer_info));
    return TPP_LINK_OK;
}

int32_t tpp_link_get_counters(const tpp_link *l, tpp_link_counters *out) {
    uint32_t n;
    int32_t rc;
    if (l == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_link_is_dead(l)) {
        return TPP_LINK_E_BAD_STATE;
    }
    rc = tpp_link_head_check(out->struct_size, out->abi_version,
                             (uint32_t)TPP_LINK_COUNTERS_SIZE_1_0);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    /* Written in place, not through a 152-byte local. The head check above made
     * out->struct_size at least TPP_LINK_COUNTERS_SIZE_1_0, so n is too, and the assert
     * below puts every counter inside those bytes: nothing is written beyond what the
     * caller said its struct holds. */
    n = out->struct_size < TPP_LINK_SIZE(tpp_link_counters)
            ? out->struct_size
            : TPP_LINK_SIZE(tpp_link_counters);
    memset(out, 0, n);
    out->struct_size = n;
    out->abi_version = TPP_LINK_ABI_VERSION;
#if TPP_LINK_COUNTERS
    TPP_LINK_STATIC_ASSERT(
        offsetof(tpp_link_counters, refused_busy) -
                offsetof(tpp_link_counters, packets_in) ==
            (TPP_LINK_COUNTER_N - 1) * sizeof(uint32_t),
        "the counters of the public struct are contiguous and in the order of the state");
    TPP_LINK_STATIC_ASSERT(
        offsetof(tpp_link_counters, packets_in) + TPP_LINK_COUNTER_N * sizeof(uint32_t) <=
            (size_t)TPP_LINK_COUNTERS_SIZE_1_0,
        "every counter lies inside the first 1.0 bytes of the struct, which every caller "
        "has");
    memcpy((uint8_t *)out + offsetof(tpp_link_counters, packets_in), l->counters,
           TPP_LINK_COUNTER_N * sizeof(uint32_t));
#endif
    return TPP_LINK_COUNTERS ? TPP_LINK_OK : TPP_LINK_E_UNSUPPORTED;
}
