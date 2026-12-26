/**
 * @file connect.h
 * The factories of the memory driver (api.md section 1.4): the transport is one end of a tpp_host_pair that the caller holds. connect takes the end
 * over, so closing the conn closes the end (tpp_host_pair_close: its send and receive then answer BAD_STATE); use borrows it and leaves it exactly as it
 * was, so the caller can use it again. The facts stated are those of the end (pair.h): a required bit the end lacks (ORDERED, RELIABLE) is UNSUPPORTED,
 * and so is a config->mtu above the unit size of the end. There is nothing to open, so IO never comes back. The nonce source is config->nonce, or the
 * board's source (TPP_BOARD_NONCE of its board.h: on a computer the operating system's generator) when the configuration gives none.
 */
#ifndef TPP_LINK_MEMORY_CONNECT_H_
#define TPP_LINK_MEMORY_CONNECT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/pair.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the application chooses for the memory driver. NULL options are the defaults. Write TPP_LINK_HEAD(tpp_link_memory_options) first. */
typedef struct tpp_link_memory_options {
    uint32_t struct_size, abi_version;   /* sizeof and TPP_LINK_ABI_VERSION, written by the caller */
    uint32_t *missing;                   /* NULL, or receives the TPP_LINK_T_* bits that were required and are missing (0 otherwise) */
} tpp_link_memory_options;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_memory_options) == 16, "memory options are 16 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_memory_options) == 12, "memory options are 12 bytes on 32 bits");
#endif

/**
 * Take end (0 or 1) of pair over and join it to a link in memory; the conn owns the end. OK; INVALID_ARGUMENT (null, end above 1, bad configuration,
 * memory not aligned); ABI_MISMATCH; BUFFER_TOO_SMALL; UNSUPPORTED; BAD_STATE (the end is closed). On any failure the end is as it was and conn is zeroed.
 */
int32_t tpp_link_memory_connect(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, const tpp_link_memory_options *options, const tpp_link_config *config,
                                void *memory, uint32_t memory_len);

/** As connect, over an end the conn only borrows: closing the conn leaves the end open and usable. */
int32_t tpp_link_memory_use(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, const tpp_link_memory_options *options, const tpp_link_config *config,
                            void *memory, uint32_t memory_len);

/** The transport half of the factories, for the C++ ones (see tpp_link_udp_attach): owned non-zero takes the end over. */
int32_t tpp_link_memory_attach(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, int owned);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_MEMORY_CONNECT_H_ */
