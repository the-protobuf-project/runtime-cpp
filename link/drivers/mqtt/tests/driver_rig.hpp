// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/driver_rig.hpp A device end and a host over the scripted
 * port, for the tests of the MQTT driver without a broker. Not shipped.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_DRIVER_RIG_HPP_
#define TPP_LINK_DRIVERS_MQTT_DRIVER_RIG_HPP_

#include <memory>
#include <string>
#include <vector>

#include "link/drivers/mqtt/tests/fake_port.hpp"
#include "link/drivers/mqtt/mqtt.h"
#include "link/drivers/mqtt/tests/mqtt_app.hpp"

namespace mqtt_test {

/// One conn of the driver at the level of the transport: what the link layer would see.
struct Wire {
  /// Makes the configuration of a link for units of at most unit bytes.
  explicit Wire(std::uint32_t unit = 1000) : app(unit) {}
  /// Closes the conn.
  ~Wire() {
    tpp_link_conn_close(&conn);
  }
  /// The event of the conn, or 0 for none; also runs a pass of the driver.
  int Event(tpp_link_conn_event* e) {
    return conn.hooks->events(conn.slot.bytes, e);
  }
  /// The unit the transport gives now (the code; the bytes are in *b).
  std::int32_t Receive(Bytes* b) {
    b->assign(2000, 0);
    std::uint32_t n = 0;
    const std::int32_t rc = conn.ops.receive(conn.ops.user, b->data(), 2000, &n);
    b->resize(n);
    return rc;
  }
  /// Sends a unit of n bytes.
  std::int32_t Send(std::uint32_t n) {
    const Bytes b(n, 7);
    return conn.ops.send(conn.ops.user, b.data(), n);
  }
  /// The memory of the link; the configuration; the link of the driver; the conn.
  std::vector<std::uint64_t> mem;
  /// The configuration.
  App app;
  /// The link of the driver.
  tpp_link_mqtt_link link = {};
  /// The conn.
  tpp_link_conn conn = {};
};

/// A device end over a fake port.
struct Dev : Wire {
  /// Makes the end of device id; rc is the code of the factory.
  explicit Dev(const char* id = "dev-1", std::uint32_t unit = 1000,
               std::uint32_t inflight = 16)
      : Wire(unit), ring(TPP_LINK_MQTT_RING(unit, 4) / 8 + 1) {
    opt.struct_size = sizeof opt;
    opt.abi_version = TPP_LINK_ABI_VERSION;
    opt.port = &port.ops;
    opt.net = &net;
    opt.broker = "x";
    opt.ring = reinterpret_cast<std::uint8_t*>(ring.data());
    opt.ring_len = static_cast<std::uint32_t>(ring.size() * 8);
    opt.unit = unit;
    opt.inflight = inflight;
    opt.rx_slots = 4;
    opt.reconnect_min_ms = 100;
    opt.reconnect_max_ms = 400;
    mem.assign((tpp_link_conn_memory_size(&app.cfg) + 7U) / 8U + 1U, 0U);
    rc = tpp_link_mqtt_device_connect(&conn, &link, id, &opt, &app.cfg, mem.data(),
                                      static_cast<std::uint32_t>(mem.size() * 8));
  }
  /// Closes the conn while the port still exists: the close sends the DISCONNECT through
  /// it, and the base class would close it after the port was destroyed.
  ~Dev() {
    tpp_link_conn_close(&conn);
  }
  /// Runs passes until the device is up: CONNACK with the Receive Maximum rm, the SUBACK;
  /// true when the UP event came.
  bool BringUp(std::int32_t rm = 10, std::uint32_t max_packet = 0) {
    tpp_link_conn_event e;
    Event(&e);
    port.Connack(rm, max_packet);
    Event(&e);
    port.Event(TPP_MQTT_EV_SUBACK, 1);
    return Event(&e) == 1 && e.kind == static_cast<std::uint32_t>(TPP_LINK_CONN_UP);
  }
  /// The scripted port; the options; the connection; the code of the factory; the ring.
  FakePort port;
  /// The options.
  tpp_link_mqtt_options opt = {};
  /// The connection.
  tpp_link_mqtt_net net = {};
  /// The code of the factory.
  std::int32_t rc = -99;
  /// The ring.
  std::vector<std::uint64_t> ring;
};

/// A host over a fake port, with a table of eight links.
struct Hst {
  /// Starts a host that serves devices (or the wildcard when empty); rc is the code of
  /// the start.
  explicit Hst(std::vector<const char*> devices = {}, std::uint32_t unit = 1000)
      : unit_(unit), list(std::move(devices)), ring(TPP_LINK_MQTT_RING(unit, 4) / 8 + 1) {
    opt.struct_size = sizeof opt;
    opt.abi_version = TPP_LINK_ABI_VERSION;
    opt.port = &port.ops;
    opt.net = &net;
    opt.broker = "x";
    opt.client_id = "host-1";
    opt.ring = reinterpret_cast<std::uint8_t*>(ring.data());
    opt.ring_len = static_cast<std::uint32_t>(ring.size() * 8);
    opt.unit = unit;
    opt.rx_slots = 4;
    opt.links = table;
    opt.max_links = 8;
    opt.devices = list.empty() ? nullptr : list.data();
    opt.n_devices = static_cast<std::uint32_t>(list.size());
    rc = tpp_link_mqtt_host_start(&opt);
  }
  /// The link to a device; the code is in last.
  Wire* Link(const char* id) {
    wires.push_back(std::make_unique<Wire>(unit_));
    Wire& w = *wires.back();
    w.mem.assign((tpp_link_conn_memory_size(&w.app.cfg) + 7U) / 8U + 1U, 0U);
    last = tpp_link_mqtt_host_link(&w.conn, &w.link, &net, id, &w.app.cfg, w.mem.data(),
                                   static_cast<std::uint32_t>(w.mem.size() * 8));
    if (last != 0) {
      wires.pop_back();
      return nullptr;
    }
    return &w;
  }
  /// Closes the links before the connection goes.
  ~Hst() {
    wires.clear();
  }
  /// The scripted port; the options; the connection; the table; the code of the start and
  /// of the latest link.
  FakePort port;
  /// The options.
  tpp_link_mqtt_options opt = {};
  /// The connection.
  tpp_link_mqtt_net net = {};
  /// The table of links.
  tpp_link_mqtt_link* table[8] = {};
  /// The codes.
  std::int32_t rc = -99, last = 0;
  /// The unit size, the list, the ring and the links.
  std::uint32_t unit_;
  /// The list of devices.
  std::vector<const char*> list;
  /// The ring.
  std::vector<std::uint64_t> ring;
  /// The links made.
  std::vector<std::unique_ptr<Wire>> wires;
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_DRIVER_RIG_HPP_
