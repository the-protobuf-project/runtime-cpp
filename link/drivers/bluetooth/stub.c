// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/stub.c The port of a build without a Bluetooth stack:
 * every function says UNSUPPORTED, so that Connect and Use of the same application source
 * build on a computer and refuse at run time. @ingroup link_bluetooth */
#include <stddef.h>

#include "link/drivers/bluetooth/port.h"

int32_t tpp_bt_port_register(tpp_bt_port *port, uint32_t encrypted) {
    (void)port;
    (void)encrypted;
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_bt_port_bind(tpp_bt_port *port, tpp_bt_sink *sink) {
    (void)port;
    (void)sink;
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_bt_port_start(tpp_bt_port *port, const char *name) {
    (void)port;
    (void)name;
    return TPP_LINK_E_UNSUPPORTED;
}

void tpp_bt_port_stop(tpp_bt_port *port) {
    (void)port;
}

int32_t tpp_bt_port_notify(tpp_bt_port *port, const uint8_t *unit, uint32_t len) {
    (void)port;
    (void)unit;
    (void)len;
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_bt_port_disconnect(tpp_bt_port *port) {
    (void)port;
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_bt_port_error(const tpp_bt_port *port) {
    (void)port;
    return 0;
}
