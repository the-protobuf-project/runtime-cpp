// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/client_rig.hpp The rig of the tests of the
 * minimal MQTT client: a listener on 127.0.0.1, the client, and the broker's side of one
 * connection. Tests only. @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_CLIENT_RIG_HPP_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_CLIENT_RIG_HPP_

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "link/platforms/stacks/mqtt/client/client.h"
#include "link/platforms/stacks/mqtt/client/peer.h"
#include "tpp/link.h"
#include "tpp/link/codes.h"

namespace {

/// A byte string.
using Bytes = std::vector<uint8_t>;

/// The client, a listener and the broker side of one connection.
class Rig : public ::testing::Test {
 protected:
  /// Opens the listener and makes the client.
  void SetUp() override {
    listener_ = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(bind(listener_, reinterpret_cast<sockaddr*>(&a), sizeof a), 0);
    ASSERT_EQ(listen(listener_, 1), 0);
    socklen_t n = sizeof a;
    getsockname(listener_, reinterpret_cast<sockaddr*>(&a), &n);
    broker_ = "127.0.0.1:" + std::to_string(ntohs(a.sin_port));
    buf_.resize(TPP_MQTT_CLIENT_BUFFER(300));
    ASSERT_EQ(tpp_mqtt_client_init(&c_, buf_.data(), static_cast<uint32_t>(buf_.size()),
                                   nullptr, &ops_),
              0);
  }
  /// Closes the client and both ends.
  void TearDown() override {
    ops_.close(ops_.user);
    if (peer_ >= 0) {
      close(peer_);
    }
    close(listener_);
  }
  /// Starts the connection and the broker's side of it: accepts, reads the CONNECT.
  /// @param keep_alive the keep-alive in seconds
  void Connect(uint32_t keep_alive = 60) {
    tpp_mqtt_params p = {sizeof p,
                         TPP_LINK_ABI_VERSION,
                         broker_.c_str(),
                         "dev",
                         nullptr,
                         nullptr,
                         0,
                         keep_alive,
                         8};
    ASSERT_EQ(ops_.connect(ops_.user, &p), 0);
    pollfd pf = {listener_, POLLIN, 0};
    ASSERT_EQ(poll(&pf, 1, 2000), 1);
    peer_ = accept(listener_, nullptr, nullptr);
    Bytes b = Read(true);
    tpp_mqtt_peer_connect pc;
    ASSERT_EQ(tpp_mqtt_peer_dec_connect(b.data(), static_cast<uint32_t>(b.size()), &pc),
              0);
  }
  /// Runs the client until it has an event (or 2 s); *got says whether it has. @param got
  /// receives whether an event came, or nullptr @return the event (zeroed when none came)
  tpp_mqtt_event Next(bool* got = nullptr) {
    tpp_mqtt_event ev = {};
    for (int i = 0; i < 400; i++) {
      if (ops_.next(ops_.user, &ev) == 1) {
        if (got) {
          *got = true;
        }
        return ev;
      }
      ops_.wait(ops_.user, ops_.now_ms(ops_.user) + 5);
    }
    if (got) {
      *got = false;
    }
    return ev;
  }
  /// One whole packet of the client, read by the broker's side. @param pump true to run
  /// the client while waiting @return the bytes, the packet or what came before 2 s
  Bytes Read(bool pump = false) {
    Bytes b;
    for (int i = 0; i < 400; i++) {
      pollfd pf = {peer_, POLLIN, 0};
      if (poll(&pf, 1, 0) == 1) {
        uint8_t x[512];
        const ssize_t n = recv(peer_, x, sizeof x, 0);
        if (n <= 0) {
          break;
        }
        b.insert(b.end(), x, x + n);
        uint32_t total = 0;
        if (tpp_mqtt_frame(b.data(), static_cast<uint32_t>(b.size()), &total) == 1 &&
            total <= b.size()) {
          return b;
        }
      }
      if (pump) {
        tpp_mqtt_event ev;
        ops_.next(ops_.user,
                  &ev);  // lets the client finish its connect and write what it still has
      }
      usleep(5000);
    }
    return b;
  }
  /// Writes bytes as the broker. @param b the bytes
  void Send(const Bytes& b) {
    ASSERT_EQ(send(peer_, b.data(), b.size(), 0), static_cast<ssize_t>(b.size()));
  }
  /// A CONNACK of success with the properties that present says. @param present the
  /// TPP_MQTT_HAS_* to send @param ka the Server Keep Alive @return the packet
  Bytes Connack(uint32_t present = 0, uint32_t ka = 0) {
    tpp_mqtt_connack c = {0, present, 8, 0, 1, 1, ka, 0};
    Bytes b(64);
    b.resize(
        static_cast<size_t>(tpp_mqtt_peer_enc_connack(b.data(), 64, &c, 0, nullptr, 0)));
    return b;
  }
  int listener_ = -1;  ///< the listener
  int peer_ = -1;      ///< the accepted connection, or -1
  /// The address of the listener.
  std::string broker_;
  /// The memory of the client.
  Bytes buf_;
  /// The client.
  tpp_mqtt_client c_;
  /// The table of the client.
  tpp_mqtt_ops ops_;
};

}  // namespace

#endif  // TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_CLIENT_RIG_HPP_
