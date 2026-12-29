// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/bluetooth/test/fake_port.cc The port functions of port.h over the fake stack. @ingroup link_bluetooth */
#include <string>

#include "link/drivers/bluetooth/test/fake.h"

namespace btfake {

std::int32_t Stack::PortRegister(std::uint32_t enc) {
  const std::lock_guard<std::mutex> lock(m_);
  registers++;
  if (fail_register_) {
    error = 77;
    return TPP_LINK_E_IO;
  }
  if (registered && encrypted != enc) return TPP_LINK_E_BAD_STATE;
  if (!registered) table_changes++;  // the attribute table is made once
  registered = true;
  encrypted = enc;
  return TPP_LINK_OK;
}

std::int32_t Stack::PortBind(tpp_bt_sink* sink) {
  const std::lock_guard<std::mutex> lock(m_);  // holding it is what makes unbinding return only when no callback can post
  if (sink == nullptr) {
    sink_ = nullptr;
    unbinds++;
    log.emplace_back("unbind");
    return TPP_LINK_OK;
  }
  if (!registered || sink_ != nullptr) return TPP_LINK_E_BAD_STATE;
  sink_ = sink;
  binds++;
  preferred_unit = tpp_bt_sink_max_unit(sink);
  if (connected_) {  // a central that is there already: say so, in the order of the events
    PostLocked(TPP_BT_CONNECTED, generation_, 0, {});
    PostLocked(TPP_BT_MTU, generation_, att_, {});
    if (subscribed_) PostLocked(TPP_BT_SUBSCRIBED, generation_, 1, {});
  }
  return TPP_LINK_OK;
}

std::int32_t Stack::PortStart(const char* n) {
  const std::lock_guard<std::mutex> lock(m_);
  starts++;
  if (fail_start_) {
    error = 77;
    return TPP_LINK_E_IO;
  }
  name = n;
  running = true;
  return TPP_LINK_OK;
}

void Stack::PortStop() {
  const std::lock_guard<std::mutex> lock(m_);
  stops++;
  log.emplace_back("stop");
  running = false;
  DropLocked(0x16);
}

std::int32_t Stack::PortNotify(const std::uint8_t* unit, std::uint32_t len) {
  std::unique_lock<std::mutex> lock(m_);
  notifies++;
  log.emplace_back("notify");
  offered.emplace_back(unit, unit + len);
  if (!connected_ || !subscribed_) {  // spec.md 4.6: no notification before the CCCD write
    violations++;
    return TPP_LINK_E_BAD_STATE;
  }
  if (len + 3U > static_cast<std::uint32_t>(att_)) {
    violations++;
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  if (open_) violations++;  // spec.md 4.6: one notification is open at a time
  if (fail_rc_ != 0) return fail_rc_;
  open_ = true;
  open_unit_.assign(unit, unit + len);
  std::int32_t value = 0;
  if (!outcomes_.empty()) {
    value = outcomes_.front();
    outcomes_.pop_front();
  }
  if (hold_) return TPP_LINK_OK;
  if (inline_) {
    Finish(value, open_unit_, generation_);
    return TPP_LINK_OK;
  }
  const Bytes copy = open_unit_;
  const int generation = generation_;
  lock.unlock();
  Run([this, value, copy, generation] {
    const std::lock_guard<std::mutex> l(m_);
    Finish(value, copy, generation);
  }, delay_ms_);
  return TPP_LINK_OK;
}

std::int32_t Stack::PortDisconnect() {
  {
    const std::lock_guard<std::mutex> lock(m_);
    disconnects++;
    log.emplace_back("disconnect");
    if (!connected_) return TPP_LINK_E_BAD_STATE;
    if (quiet_) return TPP_LINK_OK;
  }
  Run([this] {
    const std::lock_guard<std::mutex> lock(m_);
    DropLocked(0x16);
  });
  return TPP_LINK_OK;
}

}  // namespace btfake

extern "C" {
int32_t tpp_bt_port_register(tpp_bt_port*, uint32_t encrypted) { return btfake::Stack::Get().PortRegister(encrypted); }
int32_t tpp_bt_port_bind(tpp_bt_port*, tpp_bt_sink* sink) { return btfake::Stack::Get().PortBind(sink); }
int32_t tpp_bt_port_start(tpp_bt_port*, const char* name) { return btfake::Stack::Get().PortStart(name); }
void tpp_bt_port_stop(tpp_bt_port*) { btfake::Stack::Get().PortStop(); }
int32_t tpp_bt_port_notify(tpp_bt_port*, const uint8_t* unit, uint32_t len) { return btfake::Stack::Get().PortNotify(unit, len); }
int32_t tpp_bt_port_disconnect(tpp_bt_port*) { return btfake::Stack::Get().PortDisconnect(); }
int32_t tpp_bt_port_error(const tpp_bt_port*) { return btfake::Stack::Get().error; }
}
