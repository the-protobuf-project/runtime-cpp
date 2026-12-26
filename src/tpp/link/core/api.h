/**
 * @file api.h
 * The api module: the checks every public entry point makes (null, ABI, ranges, callback guard), the validation of a configuration, and
 * the arithmetic of the block layout. These are implemented; they are the only part of the core that is not a stub.
 *
 * Conventions of the internal interfaces (all modules):
 *  - a function takes the link first and reads the time of the entry point with tpp_link_now(l) (layout.h);
 *  - it returns TPP_LINK_OK, or a negative TPP_LINK_E_*; a stub returns TPP_LINK_E_UNSUPPORTED (marked TODO(core));
 *  - "nothing there" (no pending ACK, no timer, no packet ready) is TPP_LINK_E_NOT_FOUND;
 *  - a wire check that fails is TPP_LINK_E_INVALID_ARGUMENT and the reason is counted by the caller or named in a drop field;
 *  - only events.c calls an application callback; a module below the session never loses the session itself.
 */
#ifndef TPP_LINK_CORE_API_H_
#define TPP_LINK_CORE_API_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** True when the struct of the caller covers field f of type T (api.md section 3, macro TPP_LINK_HAS): offset + size is inside struct_size. */
#define TPP_LINK_HAS(s, T, f) ((uint32_t)(offsetof(T, f) + sizeof(((const T *)0)->f)) <= (s)->struct_size)

/** Checks the head of a caller struct: ABI_MISMATCH for another major version or a struct_size below min_size, else OK. */
int32_t tpp_link_head_check(uint32_t struct_size, uint32_t abi_version, uint32_t min_size);

/** Entry guard: INVALID_ARGUMENT for a NULL link, BAD_STATE inside a callback unless in_callback_ok, else records now_ms and returns OK. */
int32_t tpp_link_api_enter(tpp_link *l, uint64_t now_ms, uint32_t in_callback_ok);

/** Validates cfg (ABI, ranges, flags, reserved); writes the normalised kept configuration to *out and the start mtu to *mtu. Touches nothing else. */
int32_t tpp_link_cfg_check(const tpp_link_config *cfg, tpp_link_kept *out, uint32_t *mtu);

/** OK when mtu is a usable unit size for k: 20..65535, and at least 24 on a datagram binding that adds the CRC trailer; else INVALID_ARGUMENT. */
int32_t tpp_link_cfg_mtu(const tpp_link_kept *k, uint32_t mtu);

/** True when the binding needs the CRC trailer: integrity or order is missing (spec.md section 4.2). */
int32_t tpp_link_cfg_crc(const tpp_link_kept *k);

/** True when the binding is a byte stream (boundaries missing): Link adds the COBS frame. */
int32_t tpp_link_cfg_stream(const tpp_link_kept *k);

/** The poll_send buffer size for unit size mtu: the mtu on a datagram binding, 1 + Fmax + 1 on a stream binding. */
uint32_t tpp_link_cfg_wire_size(const tpp_link_kept *k, uint32_t mtu);

/** Size of the stream frame buffer (Fmax of own max_packet, plus 4 with CRC); 0 on a datagram binding. */
uint32_t tpp_link_cfg_frame_cap(const tpp_link_kept *k);

/** Total bytes of the state block for k: the arrays of layout.h, both channel 0 buffers, the rx and tx pools, the frame buffer. */
uint32_t tpp_link_cfg_block_size(const tpp_link_kept *k);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_API_H_ */
