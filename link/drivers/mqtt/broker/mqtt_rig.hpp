// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/mqtt_rig.hpp A device and a host of the MQTT driver
 * over the minimal client, stepped by a test against a broker on 127.0.0.1. Not shipped.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_RIG_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_RIG_HPP_

#include <unistd.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "link/drivers/mqtt/mqtt.h"
#include "link/drivers/mqtt/tests/mqtt_app.hpp"
#include "link/platforms/stacks/mqtt/client/client.h"

namespace mqtt_test {

/// The minimal client with its memory: a table for the driver.
struct ClientBox {
  /// Makes the client for units of up to unit bytes.
  explicit ClientBox(std::uint32_t unit) : buf(TPP_MQTT_CLIENT_BUFFER(unit)) {
    init = tpp_mqtt_client_init(&c, buf.data(), static_cast<std::uint32_t>(buf.size()),
                                nullptr, &ops);
  }
  /// The code of the init, the memory, the client and its table.
  std::int32_t init;
  /// The memory of the client.
  Bytes buf;
  /// The client.
  tpp_mqtt_client c;
  /// The table of the client.
  tpp_mqtt_ops ops;
};

/// What the tests change in the options: the sizes and the waits of a node.
struct Settings {
  /// C, the in-flight limit asked, the entries of the ring (the test broker does not hold
  /// back what a client's Receive Maximum forbids, so the ring holds more than the peer's
  /// in-flight limit) and the shortest and longest wait between attempts.
  std::uint32_t unit = 1000, inflight = 16, slots = 32, wait_min = 50, wait_max = 400;
  /// The prefix of the topics (null: the default).
  const char* prefix = nullptr;
};

/// One link of a node: the application, the link, the conn and its memory.
struct Peer {
  /// The application of this link.
  explicit Peer(std::uint32_t unit, std::uint32_t seed) : app(unit, seed) {}
  /// The application, the link of the driver, the conn and the memory of the link.
  App app;
  /// The link of the driver.
  tpp_link_mqtt_link link = {};
  /// The conn.
  tpp_link_conn conn = {};
  /// The memory of the link.
  std::vector<std::uint64_t> mem;
  /// Gives the link its memory.
  void Alloc() {
    mem.assign((tpp_link_conn_memory_size(&app.cfg) + 7U) / 8U + 1U, 0U);
  }
  /// One step of the loop of this link.
  void Step() {
    app.now = tpp_os_now_ms();
    app.lk = tpp_link_conn_link(&conn);
    if (app.lk != nullptr && app.Open()) {
      app.Drive();
    }
    std::uint64_t next = 0;
    (void)tpp_link_conn_step(&conn, app.now, &next);
  }
};

/// A device end: a client, a net, one link.
class Device : public Peer {
 public:
  /// The device id and the broker address ("127.0.0.1:port") to connect to; Start makes
  /// the link.
  Device(const std::string& broker, const std::string& id, Settings s = {},
         std::uint32_t seed = 1)
      : Peer(s.unit, seed), client(s.unit), id_(id), broker_(broker), set_(s) {}
  /// Fills the options and calls the factory; the code is in rc.
  std::int32_t Start() {
    ring_.assign(TPP_LINK_MQTT_RING(set_.unit, set_.slots) / 8 + 1, 0);
    opt.struct_size = sizeof(opt);
    opt.abi_version = TPP_LINK_ABI_VERSION;
    opt.port = &client.ops;
    opt.net = &net;
    opt.broker = broker_.c_str();
    opt.prefix = set_.prefix;
    opt.ring = reinterpret_cast<std::uint8_t*>(ring_.data());
    opt.ring_len = static_cast<std::uint32_t>(ring_.size() * 8);
    opt.unit = set_.unit;
    opt.inflight = set_.inflight;
    opt.rx_slots = set_.slots;
    opt.reconnect_min_ms = set_.wait_min;
    opt.reconnect_max_ms = set_.wait_max;
    Alloc();
    rc = tpp_link_mqtt_device_connect(&conn, &link, id_.c_str(), &opt, &app.cfg,
                                      mem.data(),
                                      static_cast<std::uint32_t>(mem.size() * 8));
    app.lk = tpp_link_conn_link(&conn);
    return rc;
  }
  /// Closes the conn (DISCONNECT 0x00).
  ~Device() {
    tpp_link_conn_close(&conn);
  }
  /// The options of the factory, which a test may change before Start; the code of Start;
  /// the client; the net.
  tpp_link_mqtt_options opt = {};
  /// The code of the factory.
  std::int32_t rc = -99;
  /// The client.
  ClientBox client;
  /// The connection to the broker.
  tpp_link_mqtt_net net = {};

 private:
  /// The device id and the broker, which the options point at; the settings; the ring.
  std::string id_, broker_;
  /// The settings of this node.
  Settings set_;
  /// The memory of the ring.
  std::vector<std::uint64_t> ring_;
};

/// Runs steps of the nodes until pred holds or ms pass; true when it held.
inline bool Until(const std::function<void()>& step, const std::function<bool()>& pred,
                  std::uint32_t ms) {
  const std::uint64_t end = tpp_os_now_ms() + ms;
  while (tpp_os_now_ms() < end) {
    step();
    if (pred()) {
      return true;
    }
    usleep(500);
  }
  return pred();
}

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_RIG_HPP_
