// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/io.h
 * Internal to the minimal MQTT client: the calls to the sockets port (a dial, the end of
 * a connect, one write of the pending packet, one read). Not a public interface.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_IO_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_IO_H_

#include <stdint.h>

#include "link/platforms/stacks/mqtt/client/client.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Result of a read: the peer closed the connection. */
#define TPP_MQTT_IO_EOF 1
/** Opens a non-blocking TCP socket and starts the connect to "a.b.c.d:port": the
 * descriptor, INVALID_ARGUMENT for an address that is none, IO. @param broker the
 * address, "a.b.c.d:port" @return the descriptor, or an error code as above */
int tpp_mqtt_io_dial(const char *broker);

/** Whether the connect of fd is done: 1 yes, 0 not yet, -1 it failed. @param fd the
 * socket @return 1, 0 or -1 as above */
int tpp_mqtt_io_done(int fd);

/** Writes what is left of the packet at c->tx: OK (all out, or the system took part and
 * will take the rest), IO (the connection is gone). Sets c->tx_off. @param c the client
 * @return TPP_LINK_OK or TPP_LINK_E_IO */
int32_t tpp_mqtt_io_write(tpp_mqtt_client *c);

/** Reads what the system has into the free part of c->rx: OK (some, or none now),
 * TPP_MQTT_IO_EOF, IO. @param c the client @return TPP_LINK_OK, TPP_MQTT_IO_EOF or
 * TPP_LINK_E_IO */
int32_t tpp_mqtt_io_read(tpp_mqtt_client *c);

/** Closes fd; harmless for a negative one. @param fd the socket, or a negative value */
void tpp_mqtt_io_close(int fd);

/** Sleeps on fd (and the signal wake when given) for ms milliseconds (below 0: for ever);
 * fd may be -1. @param fd the socket, or -1 @param wake the signal, or NULL @param ms the
 * milliseconds to sleep, below 0 for ever */
void tpp_mqtt_io_sleep(int fd, tpp_os_signal *wake, int ms);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_IO_H_ */
