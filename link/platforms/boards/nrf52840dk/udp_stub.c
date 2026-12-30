// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/nrf52840dk/udp_stub.c The UDP driver of a board that has
   no sockets port (the nRF52840 DK): every factory answers UNSUPPORTED and leaves nothing
   behind, so that the same application source (udp::Connect, udp::Use, and their C twins)
   builds here and refuses at run time, as the Bluetooth stub does for a build without a
   stack. See link/drivers/udp/connect.h. @ingroup link_boards */
#include <string.h>

#include "link/drivers/udp/connect.h"

int32_t tpp_link_udp_connect(tpp_link_conn *conn, const char *address,
                             const tpp_link_udp_options *options,
                             const tpp_link_config *config, void *memory,
                             uint32_t memory_len) {
    (void)address;
    (void)options;
    (void)config;
    (void)memory;
    (void)memory_len;
    if (conn != NULL) {
        memset(conn, 0, sizeof *conn);
    }
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_udp_use(tpp_link_conn *conn, int socket,
                         const tpp_link_udp_options *options,
                         const tpp_link_config *config, void *memory,
                         uint32_t memory_len) {
    (void)socket;
    return tpp_link_udp_connect(conn, NULL, options, config, memory, memory_len);
}

int32_t tpp_link_udp_attach(tpp_link_conn *conn, const char *address, int socket,
                            const tpp_link_udp_options *options) {
    (void)conn;
    (void)address;
    (void)socket;
    (void)options;
    return TPP_LINK_E_UNSUPPORTED;
}
