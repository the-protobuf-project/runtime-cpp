// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/api.h
 * The api module: the checks every public entry point makes (null, ABI, ranges, callback
 * guard), the validation of a configuration, and the arithmetic of the block layout.
 * These are implemented; they are the only part of the core that is not a stub.
 *
 * Conventions of the internal interfaces (all modules):
 *  - a function takes the link first and reads the time of the entry point with
 * tpp_link_now(l) (layout.h);
 *  - it returns TPP_LINK_OK, or a negative TPP_LINK_E_*; a stub returns
 * TPP_LINK_E_UNSUPPORTED (marked TODO(core));
 *  - "nothing there" (no pending ACK, no timer, no packet ready) is TPP_LINK_E_NOT_FOUND;
 *  - a wire check that fails is TPP_LINK_E_INVALID_ARGUMENT and the reason is counted by
 * the caller or named in a drop field;
 *  - only events.c calls an application callback; a module below the session never loses
 * the session itself.
 * @ingroup link_core */
#ifndef TPP_LINK_CORE_API_H_
#define TPP_LINK_CORE_API_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** True when the struct of the caller covers field f of type T (api.md section 3, macro
 * TPP_LINK_HAS): offset + size is inside struct_size. */
#define TPP_LINK_HAS(s, T, f) \
    ((uint32_t)(offsetof(T, f) + sizeof(((const T *)0)->f)) <= (s)->struct_size)

/**
 * The size of each public struct that a caller passes in, as of ABI 1.0 (api.md section
 * 3, rules 5, 8 and 9), on 32-bit and on 64-bit targets. A struct_size at or above it is
 * accepted, also when a later version appends fields and sizeof grows: the checks name
 * these, never the current sizeof.
 */
#if UINTPTR_MAX == 0xFFFFFFFFu
/** The 1.0 sizes of the caller's structs on 32-bit targets. */
enum { /** @{ */
    TPP_LINK_CONFIG_SIZE_1_0 = 108,
    TPP_LINK_PUBLISH_ARGS_SIZE_1_0 = 36,
    TPP_LINK_CALL_ARGS_SIZE_1_0 = 36,
    TPP_LINK_PEER_INFO_SIZE_1_0 = 48,
    TPP_LINK_COUNTERS_SIZE_1_0 =
        152 /**< the 1.0 sizeof of tpp_link_config, tpp_link_publish_args, tpp_link_call_args, tpp_link_peer_info and tpp_link_counters */ /** @} */
};
#else
/** The 1.0 sizes of the caller's structs on 64-bit targets. */
enum { /** @{ */
    TPP_LINK_CONFIG_SIZE_1_0 = 136,
    TPP_LINK_PUBLISH_ARGS_SIZE_1_0 = 48,
    TPP_LINK_CALL_ARGS_SIZE_1_0 = 48,
    TPP_LINK_PEER_INFO_SIZE_1_0 = 48,
    TPP_LINK_COUNTERS_SIZE_1_0 =
        152 /**< the 1.0 sizeof of tpp_link_config, tpp_link_publish_args, tpp_link_call_args, tpp_link_peer_info and tpp_link_counters */ /** @} */
};
#endif
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_config) >= TPP_LINK_CONFIG_SIZE_1_0 &&
                           sizeof(tpp_link_publish_args) >=
                               TPP_LINK_PUBLISH_ARGS_SIZE_1_0 &&
                           sizeof(tpp_link_call_args) >= TPP_LINK_CALL_ARGS_SIZE_1_0 &&
                           sizeof(tpp_link_peer_info) >= TPP_LINK_PEER_INFO_SIZE_1_0 &&
                           sizeof(tpp_link_counters) >= TPP_LINK_COUNTERS_SIZE_1_0,
                       "a public struct got smaller than its 1.0 size");

/** True after tpp_link_deinit: the block is the caller's again, so no entry point may
 * write to it or trust what it holds (it answers BAD_STATE). @param l the link @return 1
 * after tpp_link_deinit, else 0 */
static inline int tpp_link_is_dead(const tpp_link *l) {
    return l->session.state == (uint8_t)TPP_LINK_STATE_DEAD;
}

/** Checks the head of a caller struct: ABI_MISMATCH for another major version or a
 * struct_size below min_size, else OK. @param struct_size the caller's struct_size
 * @param abi_version the caller's abi_version @param min_size the smallest struct_size
 * accepted
 * @return TPP_LINK_OK, or TPP_LINK_E_ABI_MISMATCH */
int32_t tpp_link_head_check(uint32_t struct_size, uint32_t abi_version,
                            uint32_t min_size);

/**
 * Entry guard of every entry point that takes now_ms: INVALID_ARGUMENT for a NULL link,
 * BAD_STATE inside a callback unless in_callback_ok, else records now_ms, runs the timers
 * that are due (spec.md section 1; not from inside a callback, which only queues) and
 * returns OK.
 * @param l the link @param now_ms the caller's time in ms @param in_callback_ok 1 when
 * the entry point may be called from inside a callback @return TPP_LINK_OK,
 * TPP_LINK_E_INVALID_ARGUMENT or TPP_LINK_E_BAD_STATE
 */
int32_t tpp_link_api_enter(tpp_link *l, uint64_t now_ms, uint32_t in_callback_ok);

/**
 * Validates cfg (ABI, ranges, flags, reserved); writes the normalised kept configuration
 * to *out and the start mtu to *mtu. Touches nothing else. *out is built in place: when
 * the result is not OK its content is unspecified (the callers read it only on OK), *mtu
 * is untouched.
 * @param cfg the caller's configuration @param out receives the kept configuration
 * @param mtu receives the start mtu @return TPP_LINK_OK, or the error of the first check
 * that fails
 */
int32_t tpp_link_cfg_check(const tpp_link_config *cfg, tpp_link_kept *out, uint32_t *mtu);

/** OK when mtu is a usable unit size for k: 20..65535, and at least 24 on a datagram
 * binding that adds the CRC trailer; else INVALID_ARGUMENT. @param k the kept
 * configuration @param mtu the unit size @return TPP_LINK_OK, or
 * TPP_LINK_E_INVALID_ARGUMENT */
int32_t tpp_link_cfg_mtu(const tpp_link_kept *k, uint32_t mtu);

/** True when the binding needs the CRC trailer: integrity or order is missing (spec.md
 * section 4.2). Inline: the call cost more than the test. @param k the kept configuration
 * @return 1 when the CRC trailer is needed, else 0 */
static inline int32_t tpp_link_cfg_crc(const tpp_link_kept *k) {
    return (k->transport_flags & (TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED)) !=
           (TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED);
}

/**
 * True when the binding is a byte stream (boundaries missing): Link adds the COBS frame.
 * Inline, for the same reason. With the build option TPP_LINK_STREAM 0 it is 0 for every
 * link (tpp_link_cfg_check refuses the other), so the stream code folds away.
 * @param k the kept configuration @return 1 on a byte stream, else 0
 */
static inline int32_t tpp_link_cfg_stream(const tpp_link_kept *k) {
    return TPP_LINK_STREAM != 0 && (k->transport_flags & TPP_LINK_T_BOUNDARIES) == 0u;
}

/** The poll_send buffer size for unit size mtu: the mtu on a datagram binding, 1 + Fmax +
 * 1 on a stream binding. @param k the kept configuration @param mtu the unit size @return
 * the size in bytes */
uint32_t tpp_link_cfg_wire_size(const tpp_link_kept *k, uint32_t mtu);

/** Size of the stream frame buffer (Fmax of own max_packet, plus 4 with CRC); 0 on a
 * datagram binding. @param k the kept configuration @return the size in bytes */
uint32_t tpp_link_cfg_frame_cap(const tpp_link_kept *k);

/** Total bytes of the state block for k: the arrays of layout.h, both channel 0 buffers,
 * the rx and tx pools, the frame buffer. @param k the kept configuration @return the size
 * in bytes */
uint32_t tpp_link_cfg_block_size(const tpp_link_kept *k);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_API_H_ */
