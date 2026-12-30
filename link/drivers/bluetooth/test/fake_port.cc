// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/bluetooth/test/fake_port.cc The port functions of port.h over the fake stack, and the records that the stack posts to the binding. @ingroup link_bluetooth */
#include <string>

#include "link/drivers/bluetooth/test/fake.h"

namespace btfake {

/// Posts one record to the bound binding (nothing when none is bound) and counts the posts it refused.
void Stack::PostLocked(int kind, int generation, int value, const Bytes& bytes) {
  if (sink_ == nullptr) {
    return;
  }
  const std::int32_t rc = post_rc =
      tpp_bt_post(sink_, static_cast<std::uint8_t>(kind), static_cast<std::uint8_t>(generation), value, bytes.data(), static_cast<std::uint16_t>(bytes.size()));
  if (rc == TPP_LINK_E_WOULD_BLOCK) {
    refused_posts++;
  }
}

/// Ends the connection, when there is one, and posts DISCONNECTED with reason.
void Stack::DropLocked(int reason) {
  if (!connected_) {
    return;
  }
  connected_ = subscribed_ = open_ = held_sub_ = false;
  connected = subscribed = false;
  PostLocked(TPP_BT_DISCONNECTED, generation_, reason, {});
}

/// Reports the open notification with value, unless the connection of generation ended first; a taken unit goes to what the central heard.
void Stack::Finish(std::int32_t value, const Bytes& unit, int generation) {
  if (!open_ || !connected_ || generation != generation_) {
    return;  // the connection ended first: nothing is reported
  }
  open_ = false;
  if (value == 0) {
    heard_.push_back(unit);
  }
  PostLocked(TPP_BT_NOTIFIED, generation, value, {});
}

/// The port's register: counts it and remembers encrypted; with FailRegister on it answers E_IO and sets error 77.
std::int32_t Stack::PortRegister(std::uint32_t enc) {
  const std::lock_guard<std::mutex> lock(m_);
  registers++;
  if (fail_register_) {
    error = 77;
    return TPP_LINK_E_IO;
  }
  if (registered && encrypted != enc) {
    return TPP_LINK_E_BAD_STATE;
  }
  if (!registered) {
    table_changes++;  // the attribute table is made once
  }
  registered = true;
  encrypted = enc;
  return TPP_LINK_OK;
}

/// The port's bind: binds sink, or unbinds when it is null; returns only when no callback can post any more.
std::int32_t Stack::PortBind(tpp_bt_sink* sink) {
  const std::lock_guard<std::mutex> lock(m_);  // holding it is what makes unbinding return only when no callback can post
  if (sink == nullptr) {
    sink_ = nullptr;
    unbinds++;
    log.emplace_back("unbind");
    return TPP_LINK_OK;
  }
  if (!registered || sink_ != nullptr) {
    return TPP_LINK_E_BAD_STATE;
  }
  sink_ = sink;
  binds++;
  preferred_unit = tpp_bt_sink_max_unit(sink);
  if (connected_) {  // a central that is there already: say so, in the order of the events
    PostLocked(TPP_BT_CONNECTED, generation_, 0, {});
    PostLocked(TPP_BT_MTU, generation_, att_, {});
    if (subscribed_) {
      PostLocked(TPP_BT_SUBSCRIBED, generation_, 1, {});
    }
  }
  return TPP_LINK_OK;
}

/// The port's start: keeps the name n and runs; with FailStart on it answers E_IO and sets error 77.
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

/// The port's stop: stops running and ends a connection that is up.
void Stack::PortStop() {
  const std::lock_guard<std::mutex> lock(m_);
  stops++;
  log.emplace_back("stop");
  running = false;
  DropLocked(0x16);
}

/// The port's notify: takes the unit or refuses it before the subscription, and reports it as the test chose (now, later, inline or held).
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
  if (open_) {
    violations++;  // spec.md 4.6: one notification is open at a time
  }
  if (fail_rc_ != 0) {
    return fail_rc_;
  }
  open_ = true;
  open_unit_.assign(unit, unit + len);
  std::int32_t value = 0;
  if (!outcomes_.empty()) {
    value = outcomes_.front();
    outcomes_.pop_front();
  }
  if (hold_) {
    return TPP_LINK_OK;
  }
  if (inline_) {
    Finish(value, open_unit_, generation_);
    return TPP_LINK_OK;
  }
  const Bytes copy = open_unit_;
  const int generation = generation_;
  lock.unlock();
  Run(
      [this, value, copy, generation] {
        const std::lock_guard<std::mutex> l(m_);
        Finish(value, copy, generation);
      },
      delay_ms_);
  return TPP_LINK_OK;
}

/// The port's disconnect: ends the connection; BAD_STATE when there is none.
std::int32_t Stack::PortDisconnect() {
  {
    const std::lock_guard<std::mutex> lock(m_);
    disconnects++;
    log.emplace_back("disconnect");
    if (!connected_) {
      return TPP_LINK_E_BAD_STATE;
    }
    if (quiet_) {
      return TPP_LINK_OK;
    }
  }
  Run([this] {
    const std::lock_guard<std::mutex> lock(m_);
    DropLocked(0x16);
  });
  return TPP_LINK_OK;
}

}  // namespace btfake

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
