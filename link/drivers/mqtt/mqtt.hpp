// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/mqtt.hpp
 * The MQTT driver for the C++ layer (spec.md 4.7): mqtt::Connect makes a device end that
 * connects to the broker itself, mqtt::Use a device end over a client the caller
 * connected, mqtt::Start and mqtt::Link a host and its links, as udp.hpp and can.hpp do
 * for their transports. The memory of the connection to the broker (Device, Host) is the
 * caller's, static or on a stack, and must outlive the storage. The facts stated are
 * BOUNDARIES, INTEGRITY and ORDERED (never RELIABLE: the broker may take a unit and lose
 * it). The nonce source is Config::nonce or the board's.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_HPP_
#define TPP_LINK_DRIVERS_MQTT_MQTT_HPP_

#include <cstdint>

#include "link/drivers/conn/make.hpp"
#include "link/drivers/mqtt/mqtt.h"
#include "link/drivers/shared/board_nonce.hpp"

namespace tpp::link::mqtt {

/** What the application chooses for a connection to the broker; zero and null mean the
 * defaults of docs/mqtt.md. */
struct Options {
  /// The broker as the port reads it ("host:port").
  const char* broker = nullptr;
  /// The client identifier; a device end defaults to its device id, a host must give one.
  const char* client_id = nullptr;
  const char* user = nullptr;              ///< User Name, or null.
  const std::uint8_t* password = nullptr;  ///< Password, or null.
  std::uint32_t password_len = 0;          ///< The bytes of the password.
  /// The topic prefix, or null for "tpp/link".
  const char* prefix = nullptr;
  /// C, the unit size wanted, 20..65535; 0 is 1100.
  std::uint32_t unit = 0;
  /// The in-flight limit wanted, 1..64; 0 is 16 (the link uses the least of it and the
  /// broker's Receive Maximum).
  std::uint32_t inflight = 0;
  std::uint32_t keep_alive_s = 0;  ///< Keep Alive in seconds; 0 is 60.
  /// The first wait between attempts; 0 is 1000.
  std::uint32_t reconnect_min_ms = 0;
  std::uint32_t reconnect_max_ms = 0;  ///< The longest wait; 0 is 60000.
  /// Use only: the CONNACK of the client the caller connected.
  const tpp_mqtt_connack* connack = nullptr;
  /// A host without a list: a unit came from a device with no link.
  std::int32_t (*on_unknown)(void*, const std::uint8_t*, std::uint32_t) = nullptr;
  /// Passed to on_unknown.
  void* on_unknown_user = nullptr;
};

/** The memory of a device end: the connection to the broker, the link and the hand-over
 * ring for units of at most Unit bytes and Slots units held. */
template <std::uint32_t Unit = TPP_LINK_MQTT_DEFAULT_UNIT, std::uint32_t Slots = 4>
struct Device {
  /// The connection.
  tpp_link_mqtt_net net = {};
  tpp_link_mqtt_link link = {};  ///< The link.
  /// The hand-over ring.
  alignas(8) std::uint8_t ring[TPP_LINK_MQTT_RING(Unit, Slots)] = {};
};

/** The memory of a host: the connection, the table of Links links and the ring. */
template <std::uint32_t Links, std::uint32_t Unit = TPP_LINK_MQTT_DEFAULT_UNIT,
          std::uint32_t Slots = 4>
struct Host {
  /// The connection.
  tpp_link_mqtt_net net = {};
  /// The table of the net.
  tpp_link_mqtt_link* table[Links] = {};
  /// The memory of the links.
  tpp_link_mqtt_link links[Links] = {};
  /// The hand-over ring.
  alignas(8) std::uint8_t ring[TPP_LINK_MQTT_RING(Unit, Slots)] = {};
};

/** The options as the C driver takes them, for a net, a ring and the sizes. @param o the
 * options @param port the MQTT port @param net the connection state @param ring the ring
 * of messages in flight @param ring_len its bytes @param slots its entries @return the
 * options as the C driver takes them, for a net, a ring and the sizes */
inline tpp_link_mqtt_options ToC(const Options& o, const tpp_mqtt_ops& port,
                                 tpp_link_mqtt_net* net, std::uint8_t* ring,
                                 std::uint32_t ring_len, std::uint32_t slots) {
  tpp_link_mqtt_options c = {};
  c.struct_size = sizeof c;
  c.abi_version = TPP_LINK_ABI_VERSION;
  c.port = &port;
  c.net = net;
  c.broker = o.broker;
  c.client_id = o.client_id;
  c.user = o.user;
  c.password = o.password;
  c.password_len = o.password_len;
  c.prefix = o.prefix;
  c.ring = ring;
  c.ring_len = ring_len;
  c.unit = o.unit;
  c.inflight = o.inflight;
  c.rx_slots = slots;
  c.keep_alive_s = o.keep_alive_s;
  c.reconnect_min_ms = o.reconnect_min_ms;
  c.reconnect_max_ms = o.reconnect_max_ms;
  c.connack = o.connack;
  c.on_unknown = o.on_unknown;
  c.on_unknown_user = o.on_unknown_user;
  return c;
}

/**
 * A device end: connects to the broker over port, subscribes to
 `<prefix>/<device_id>/to-device` and builds the link in storage; the link is up when the
 broker has
 * said that it will take it (docs/mqtt.md). InvalidArgument (the id, the prefix, a unit
 below 20, options->connack set), Unsupported or BadState (the storage is in use).
 @param storage the caller memory the object is built in @param memory the memory of the
 device end @param port the MQTT port @param device_id the id of this device @param config
 the configuration @param options the options @return the connection, or the error as
 above */
template <Limits L, std::uint32_t Unit, std::uint32_t Slots>
Result<Connection> Connect(Storage<L>& storage, Device<Unit, Slots>& memory,
                           const tpp_mqtt_ops& port, const char* device_id,
                           const Config& config, Options options = {}) {
  options.unit = options.unit != 0 ? options.unit : Unit;
  const tpp_link_mqtt_options c =
      ToC(options, port, &memory.net, memory.ring, sizeof memory.ring, Slots);
  return detail::Make(
      storage, config, detail::BoardNonce, 0, nullptr, [&](tpp_link_conn& conn) {
        return options.connack != nullptr
                   ? TPP_LINK_E_INVALID_ARGUMENT
                   : tpp_link_mqtt_device_attach(&conn, &memory.link, device_id, &c);
      });
}

/** A device end over a client the caller connected (options.connack is required); the
 * storage never connects again and never closes the client. @param storage the caller
 * memory the object is built in @param memory the memory of the device end @param port
 * the MQTT port of a connected client @param device_id the id of this device
 * @param config the configuration @param options the options, with connack @return the
 * connection, or the error as above */
template <Limits L, std::uint32_t Unit, std::uint32_t Slots>
Result<Connection> Use(Storage<L>& storage, Device<Unit, Slots>& memory,
                       const tpp_mqtt_ops& port, const char* device_id,
                       const Config& config, Options options) {
  options.unit = options.unit != 0 ? options.unit : Unit;
  const tpp_link_mqtt_options c =
      ToC(options, port, &memory.net, memory.ring, sizeof memory.ring, Slots);
  return detail::Make(
      storage, config, detail::BoardNonce, 0, nullptr, [&](tpp_link_conn& conn) {
        return options.connack == nullptr
                   ? TPP_LINK_E_INVALID_ARGUMENT
                   : tpp_link_mqtt_device_attach(&conn, &memory.link, device_id, &c);
      });
}

/**
 * Starts the connection of a host (options.client_id is required). devices is the list it
 serves (n entries, one subscription each), or null for the wildcard, with
 * options.on_unknown to start links from what it hears. InvalidArgument or Unsupported.
 @param memory the memory of the host @param port the MQTT port @param options the options
 @param devices the ids of the devices it serves, or null for any @param n their number
 @return Status::Ok, or the error as above */
template <std::uint32_t Links, std::uint32_t Unit, std::uint32_t Slots>
Status Start(Host<Links, Unit, Slots>& memory, const tpp_mqtt_ops& port,
             const Options& options, const char* const* devices = nullptr,
             std::uint32_t n = 0) {
  Options o = options;
  o.unit = o.unit != 0 ? o.unit : Unit;
  tpp_link_mqtt_options c =
      ToC(o, port, &memory.net, memory.ring, sizeof memory.ring, Slots);
  c.links = memory.table;
  c.max_links = Links;
  c.devices = devices;
  c.n_devices = n;
  return Status::from_c(tpp_link_mqtt_host_start(&c));
}

/** One pass of the connection of a host: call it from the loop of a host that has no link
 * yet (mqtt::Link makes them; with links their pumps do it). @param memory the memory of
 * the host */
template <std::uint32_t Links, std::uint32_t Unit, std::uint32_t Slots>
void Pump(Host<Links, Unit, Slots>& memory) {
  tpp_link_mqtt_host_pump(&memory.net);
}

/** The link of a started host to one device; closing the Connection ends the link and
 * keeps the connection. InvalidArgument, WouldBlock (the table is full) or BadState.
 * @param storage the caller memory the object is built in @param memory the memory of the
 * started host @param device_id the id of the device @param config the configuration
 * @return the connection, or the error as above */
template <Limits L, std::uint32_t Links, std::uint32_t Unit, std::uint32_t Slots>
Result<Connection> Link(Storage<L>& storage, Host<Links, Unit, Slots>& memory,
                        const char* device_id, const Config& config) {
  tpp_link_mqtt_link* free_link = nullptr;
  for (tpp_link_mqtt_link& l : memory.links) {
    free_link = free_link == nullptr && l.net == nullptr ? &l : free_link;
  }
  if (free_link == nullptr) {
    return Status::WouldBlock;
  }
  return detail::Make(
      storage, config, detail::BoardNonce, 0, nullptr, [&](tpp_link_conn& conn) {
        return tpp_link_mqtt_host_attach(&conn, free_link, &memory.net, device_id);
      });
}

}  // namespace tpp::link::mqtt

#endif  // TPP_LINK_DRIVERS_MQTT_MQTT_HPP_
