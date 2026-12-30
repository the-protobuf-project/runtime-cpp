// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/client/client.h
 * The minimal MQTT 5 client (docs/mqtt.md section 4): the client port of mqtt.h over the sockets port (TPP_SOCKETS_H), plain TCP, an IPv4 address, no TLS, no name resolution. It sends
 * CONNECT, SUBSCRIBE, PUBLISH QoS 1, PUBACK, PINGREQ and DISCONNECT and reads CONNACK, SUBACK, PUBLISH, PUBACK, PINGRESP and DISCONNECT; it keeps one packet being written and one being
 * read, no queue of its own and no allocation. The wait of a connecting or a blocked writer is a short poll (the sockets port waits for reading only). One task uses it.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_CLIENT_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_CLIENT_H_

#include <stdint.h>

#include "link/platforms/os/os.h"
#include "link/platforms/stacks/mqtt/mqtt.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The bytes of buffer a client needs for PUBLISH packets of a unit of unit bytes: room for the packet being written and the one being read, each with 256 bytes for the header and topic. */
#define TPP_MQTT_CLIENT_BUFFER(unit) (2u * ((unit) + 256u))
/** The most PUBLISH packets that wait for a PUBACK. */
#define TPP_MQTT_CLIENT_INFLIGHT 64u

/** The state of one client: caller storage; the fields are the client's. */
typedef struct tpp_mqtt_client {
    uint8_t *tx;                                  ///< the packet being written
    uint8_t *rx;                                  ///< the packet being read
    tpp_os_signal *wake;                          ///< the application's signal, or NULL
    uint64_t sent_ms;                             ///< when a packet was last written
    uint64_t heard_ms;                            ///< when anything was last read
    uint64_t ping_ms;                             ///< when the PINGREQ was sent, or 0
    uint32_t cap;                                 ///< the size of tx and of rx
    uint32_t tx_len;                              ///< the bytes of the packet to write
    uint32_t tx_off;                              ///< how much of the packet to write is out
    uint32_t rx_len;                              ///< the bytes read into rx
    uint32_t rx_used;                             ///< the bytes of the packet that was handed out and is dropped next
    uint32_t keep_alive_ms;                       ///< the keep-alive in milliseconds, 0 for none
    uint32_t n_inflight;                          ///< the PUBLISH packets that wait for a PUBACK
    int fd;                                       ///< the socket, or -1
    uint16_t next_id;                             ///< the next packet identifier
    uint16_t inflight[TPP_MQTT_CLIENT_INFLIGHT];  ///< the identifiers that wait for a PUBACK
    uint8_t state;                                ///< CLOSED, CONNECTING or OPEN
    uint8_t pad_[7];                              ///< keeps the alignment
} tpp_mqtt_client;

/** Makes a client over buffer (at least TPP_MQTT_CLIENT_BUFFER(unit) bytes) and fills *ops with its table; wake is the application's signal or NULL. OK, INVALID_ARGUMENT, BUFFER_TOO_SMALL. @param c the client @param buffer the caller memory for tx and rx @param buffer_len the bytes at buffer @param wake the application's signal, or NULL @param ops receives the table of the client @return TPP_LINK_OK, or an error code as above */
int32_t tpp_mqtt_client_init(tpp_mqtt_client *c, uint8_t *buffer, uint32_t buffer_len, tpp_os_signal *wake, tpp_mqtt_ops *ops);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_CLIENT_H_ */
