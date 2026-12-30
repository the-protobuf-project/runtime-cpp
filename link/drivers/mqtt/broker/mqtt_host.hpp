// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/broker/mqtt_host.hpp A host of the MQTT driver over the
 * minimal client, stepped by a test against a broker on 127.0.0.1. Not shipped.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_HOST_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_HOST_HPP_

#include "link/drivers/mqtt/broker/mqtt_rig.hpp"

namespace mqtt_test {

/// A host: a client, a net, and a link for each device.
class Host {
 public:
  /// The broker address and the client identifier; devices is the list it serves, or
  /// empty for the wildcard (links are then started from what it hears).
  Host(const std::string& broker, const std::string& client_id,
       std::vector<std::string> devices = {}, Settings s = {})
      : client(s.unit),
        broker_(broker),
        cid_(client_id),
        ids_(std::move(devices)),
        set_(s),
        table_(16, nullptr) {}
  /// Fills the options and starts the connection; the code is returned.
  std::int32_t Start() {
    for (auto& i : ids_) {
      list_.push_back(i.c_str());
    }
    ring_.assign(TPP_LINK_MQTT_RING(set_.unit, set_.slots) / 8 + 1, 0);
    tpp_link_mqtt_options o = {};
    o.struct_size = sizeof(o);
    o.abi_version = TPP_LINK_ABI_VERSION;
    o.port = &client.ops;
    o.net = &net;
    o.broker = broker_.c_str();
    o.client_id = cid_.c_str();
    o.prefix = set_.prefix;
    o.ring = reinterpret_cast<std::uint8_t*>(ring_.data());
    o.ring_len = static_cast<std::uint32_t>(ring_.size() * 8);
    o.unit = set_.unit;
    o.inflight = set_.inflight;
    o.rx_slots = set_.slots;
    o.reconnect_min_ms = set_.wait_min;
    o.reconnect_max_ms = set_.wait_max;
    o.links = table_.data();
    o.max_links = static_cast<std::uint32_t>(table_.size());
    o.devices = list_.empty() ? nullptr : list_.data();
    o.n_devices = static_cast<std::uint32_t>(list_.size());
    o.on_unknown = list_.empty() ? &Host::Unknown : nullptr;
    o.on_unknown_user = this;
    return tpp_link_mqtt_host_start(&o);
  }
  /// Makes the link of a device; null when the factory refused (the code is in last_rc).
  Peer* Link(const std::string& id) {
    peers.push_back(std::make_unique<Peer>(
        set_.unit, static_cast<std::uint32_t>(peers.size() + 100)));
    Peer* p = peers.back().get();
    p->Alloc();
    last_rc = tpp_link_mqtt_host_link(&p->conn, &p->link, &net, id.c_str(), &p->app.cfg,
                                      p->mem.data(),
                                      static_cast<std::uint32_t>(p->mem.size() * 8));
    if (last_rc != 0) {
      peers.pop_back();
      return nullptr;
    }
    p->app.lk = tpp_link_conn_link(&p->conn);
    return p;
  }
  /// The links, in the order they were made.
  std::vector<std::unique_ptr<Peer>> peers;
  /// The code of the latest Link.
  std::int32_t last_rc = 0;
  /// The client and the connection.
  ClientBox client;
  /// The connection to the broker.
  tpp_link_mqtt_net net = {};
  /// The devices heard that had no link, as text, and whether to start a link for each.
  std::vector<std::string> heard;
  /// True: a link is started for a device that is heard (the host without a list).
  bool auto_start = true;
  /// Steps every link; links made during the step wait for the next.
  void Step() {
    tpp_link_mqtt_host_pump(&net);  // a host with no link yet is passed by nobody else
    for (size_t i = 0; i < peers.size(); i++) {
      peers[i]->Step();
    }
  }
  /// Ends the connection with a DISCONNECT 0x00 and closes the links.
  ~Host() {
    tpp_link_mqtt_host_stop(&net);
    for (auto& p : peers) {
      tpp_link_conn_close(&p->conn);
    }
  }

 private:
  /// A unit came from a device without a link: it is noted and, when asked, a link is
  /// made for it.
  static std::int32_t Unknown(void* u, const std::uint8_t* id, std::uint32_t n) {
    auto* h = static_cast<Host*>(u);
    const std::string s(reinterpret_cast<const char*>(id), n);
    h->heard.push_back(s);
    if (h->auto_start) {
      h->Link(s);
    }
    return 0;
  }
  /// The broker, the client id, the list, the settings, the table of links and the ring.
  std::string broker_, cid_;
  /// The devices of the list.
  std::vector<std::string> ids_;
  /// The list as the driver takes it.
  std::vector<const char*> list_;
  /// The settings of this node.
  Settings set_;
  /// The table of links of the net.
  std::vector<tpp_link_mqtt_link*> table_;
  /// The memory of the ring.
  std::vector<std::uint64_t> ring_;
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_HOST_HPP_
