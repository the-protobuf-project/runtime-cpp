// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/tests/fake_port.hpp A scripted client port for the tests of
 * the MQTT driver without a broker: it records what the driver asked and gives the events
 * a test queues. Not shipped. @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_FAKE_PORT_HPP_
#define TPP_LINK_DRIVERS_MQTT_FAKE_PORT_HPP_

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "link/platforms/stacks/mqtt/mqtt.h"
#include "tpp/link.h"

namespace mqtt_test {

/// A client port that writes nothing anywhere: ops is its table.
class FakePort {
 public:
  /// Makes the table.
  FakePort() {
    ops.struct_size = sizeof ops;
    ops.abi_version = TPP_LINK_ABI_VERSION;
    ops.user = this;
    ops.connect = [](void* u, const tpp_mqtt_params* p) {
      return static_cast<FakePort*>(u)->Connect(p);
    };
    ops.subscribe = [](void* u, const std::uint8_t* f, std::uint32_t n) {
      return static_cast<FakePort*>(u)->Subscribe(f, n);
    };
    ops.publish = [](void* u, const std::uint8_t* t, std::uint32_t tn,
                     const std::uint8_t* p, std::uint32_t pn, std::uint32_t* id) {
      return static_cast<FakePort*>(u)->Publish(t, tn, p, pn, id);
    };
    ops.ack = [](void* u, std::uint32_t id) {
      return static_cast<FakePort*>(u)->Ack(id);
    };
    ops.next = [](void* u, tpp_mqtt_event* e) {
      return static_cast<FakePort*>(u)->Next(e);
    };
    ops.wait = [](void*, std::uint64_t) { return 0; };
    ops.wake = nullptr;
    ops.disconnect = [](void* u, std::uint32_t r) {
      static_cast<FakePort*>(u)->disconnects.push_back(r);
      static_cast<FakePort*>(u)->open = false;
    };
    ops.close = [](void* u) { static_cast<FakePort*>(u)->open = false; };
    ops.now_ms = [](void* u) { return static_cast<FakePort*>(u)->now; };
  }
  /// The table of the port.
  tpp_mqtt_ops ops = {};
  /// The clock the driver reads; a test moves it.
  std::uint64_t now = 1000;
  /// A connection is open (connect was called, and no disconnect or close since).
  bool open = false;
  /// How many times connect was called, and the latest client id and Receive Maximum.
  std::uint32_t connects = 0, receive_max = 0;
  /// The latest client identifier.
  std::string client_id;
  /// The filters subscribed, the topics published (with the payload sizes), the
  /// identifiers acknowledged, the reasons of the disconnects.
  std::vector<std::string> filters, topics;
  /// The payload sizes of the publishes, in order.
  std::vector<std::uint32_t> sizes;
  /// The packet identifiers acknowledged to the broker, in order.
  std::vector<std::uint32_t> acked, disconnects;
  /// When true, subscribe, publish and ack answer WOULD_BLOCK (a packet is being
  /// written).
  bool busy = false;
  /// Queues the CONNACK of a broker that takes the client: rm is the Receive Maximum (-1:
  /// absent), max_packet the Maximum Packet Size (0: absent), reason the reason code.
  void Connack(std::int32_t rm = 10, std::uint32_t max_packet = 0,
               std::uint32_t reason = 0) {
    tpp_mqtt_connack c = {};
    c.reason = reason;
    if (rm >= 0) {
      c.present |= TPP_MQTT_HAS_RECEIVE_MAX,
          c.receive_max = static_cast<std::uint32_t>(rm);
    }
    if (max_packet != 0) {
      c.present |= TPP_MQTT_HAS_MAX_PACKET, c.max_packet = max_packet;
    }
    ConnackRaw(c);
  }
  /// Queues a CONNACK as it is.
  void ConnackRaw(const tpp_mqtt_connack& c) {
    tpp_mqtt_event e = {};
    e.kind = TPP_MQTT_EV_CONNACK;
    e.connack = c;
    events.push_back({e, {}, {}});
  }
  /// Queues an event of a kind with a reason and a packet identifier.
  void Event(std::uint32_t kind, std::uint32_t reason = 0, std::uint32_t id = 0) {
    tpp_mqtt_event e = {};
    e.kind = kind;
    e.reason = reason;
    e.id = id;
    events.push_back({e, {}, {}});
  }
  /// Queues a PUBLISH of the broker.
  void Message(const std::string& topic, const std::vector<std::uint8_t>& payload,
               std::uint32_t id) {
    tpp_mqtt_event e = {};
    e.kind = TPP_MQTT_EV_MESSAGE;
    e.id = id;
    events.push_back({e, topic, payload});
  }

 private:
  /// An event with the bytes its pointers will point at.
  struct Queued {
    tpp_mqtt_event e;                   ///< The event.
    std::string topic;                  ///< Its topic.
    std::vector<std::uint8_t> payload;  ///< Its payload.
  };
  /// The connect: records.
  std::int32_t Connect(const tpp_mqtt_params* p) {
    connects++;
    open = true;
    receive_max = p->receive_max;
    client_id = p->client_id;
    return 0;
  }
  /// The subscribe: records the filter.
  std::int32_t Subscribe(const std::uint8_t* f, std::uint32_t n) {
    if (busy) {
      return TPP_LINK_E_WOULD_BLOCK;
    }
    filters.emplace_back(reinterpret_cast<const char*>(f), n);
    return 0;
  }
  /// The publish: records the topic and the size; the identifiers count from 1.
  std::int32_t Publish(const std::uint8_t* t, std::uint32_t tn, const std::uint8_t*,
                       std::uint32_t pn, std::uint32_t* id) {
    if (busy) {
      return TPP_LINK_E_WOULD_BLOCK;
    }
    topics.emplace_back(reinterpret_cast<const char*>(t), tn);
    sizes.push_back(pn);
    *id = static_cast<std::uint32_t>(topics.size());
    return 0;
  }
  /// The ack: records the identifier.
  std::int32_t Ack(std::uint32_t id) {
    if (busy) {
      return TPP_LINK_E_WOULD_BLOCK;
    }
    acked.push_back(id);
    return 0;
  }
  /// The next event of the queue.
  std::int32_t Next(tpp_mqtt_event* e) {
    if (events.empty()) {
      return 0;
    }
    cur_ = events.front();
    events.pop_front();
    *e = cur_.e;
    e->topic = reinterpret_cast<const std::uint8_t*>(cur_.topic.data());
    e->topic_len = static_cast<std::uint32_t>(cur_.topic.size());
    e->payload = cur_.payload.data();
    e->payload_len = static_cast<std::uint32_t>(cur_.payload.size());
    return 1;
  }
  /// The events to come, and the one given last (its bytes stay valid until the next
  /// call).
  std::deque<Queued> events;
  /// The event given last.
  Queued cur_ = {};
};

}  // namespace mqtt_test

#endif  // TPP_LINK_DRIVERS_MQTT_FAKE_PORT_HPP_
