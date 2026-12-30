// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/transport.h
 * The C transport description (api.md section 7): what a binding hands to the application loop.
 * Link never calls a transport; the application moves bytes between the two.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_TRANSPORT_H_
#define TPP_LINK_LINK_TRANSPORT_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** One transport binding: two operations and the facts. flags go into cfg.transport_flags, mtu into cfg.mtu. */
typedef struct tpp_link_transport_ops {
    /** @{ */ uint32_t struct_size, abi_version; /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    void *user;                                                                                                 /**< passed to send and receive */
    int32_t (*send)(void *user, const uint8_t *unit, uint32_t len);                  /**< OK or WOULD_BLOCK: the driver keeps a refused unit */
    int32_t (*receive)(void *user, uint8_t *buf, uint32_t cap, uint32_t *len);       /**< *len = 0: nothing now */
    /** @{ */ uint32_t mtu, flags; /**< the facts: the unit size and TPP_LINK_T_* */ /** @} */
} tpp_link_transport_ops;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_transport_ops) == 40, "transport_ops is 40 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_transport_ops) == 28, "transport_ops is 28 bytes on 32 bits");
#endif

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_LINK_TRANSPORT_H_ */
