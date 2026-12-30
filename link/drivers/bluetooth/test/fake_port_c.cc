// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/fake_port_c.cc The C functions of port.h, each on
 * the one fake stack (fake_port.cc has what they do). @ingroup link_bluetooth */
#include "link/drivers/bluetooth/test/fake.h"

extern "C" {
/// tpp_bt_port_register of port.h, on the one fake stack.
int32_t tpp_bt_port_register(tpp_bt_port*, uint32_t encrypted) {
  return btfake::Stack::Get().PortRegister(encrypted);
}
/// tpp_bt_port_bind of port.h, on the one fake stack.
int32_t tpp_bt_port_bind(tpp_bt_port*, tpp_bt_sink* sink) {
  return btfake::Stack::Get().PortBind(sink);
}
/// tpp_bt_port_start of port.h, on the one fake stack.
int32_t tpp_bt_port_start(tpp_bt_port*, const char* name) {
  return btfake::Stack::Get().PortStart(name);
}
/// tpp_bt_port_stop of port.h, on the one fake stack.
void tpp_bt_port_stop(tpp_bt_port*) {
  btfake::Stack::Get().PortStop();
}
/// tpp_bt_port_notify of port.h, on the one fake stack.
int32_t tpp_bt_port_notify(tpp_bt_port*, const uint8_t* unit, uint32_t len) {
  return btfake::Stack::Get().PortNotify(unit, len);
}
/// tpp_bt_port_disconnect of port.h, on the one fake stack.
int32_t tpp_bt_port_disconnect(tpp_bt_port*) {
  return btfake::Stack::Get().PortDisconnect();
}
/// tpp_bt_port_error of port.h: the last error that the fake stack set.
int32_t tpp_bt_port_error(const tpp_bt_port*) {
  return btfake::Stack::Get().error;
}
}
