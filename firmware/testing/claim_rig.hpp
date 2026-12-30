// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/claim_rig.hpp claim_rig.hpp: a device with the claim on, and a
 * host that sends ExecuteCommand as bytes, on one wire in memory. The table of the
 * fixture has no device service: its row 32 is Dim, which the application of the tests
 * does not have, so the claim takes that handler; only the id and the bytes are looked
 * at. The real table is tried by the Blink test. @ingroup fw_testing */
#ifndef TPP_FIRMWARE_TESTS_CLAIM_RIG_HPP_
#define TPP_FIRMWARE_TESTS_CLAIM_RIG_HPP_

#include <cstring>
#include <initializer_list>
#include <memory>
#include <string>

#include "rig.hpp"
#include "tpp/firmware/claim/claim_serve.hpp"
#include "tpp/hw_sim_store.hpp"

namespace tpp_fw_test {
/// The bytes of one message, as they are on the wire.
struct Raw {
  std::uint8_t data[64] = {};  ///< The bytes.
  std::uint32_t size = 0;      ///< How many.
};
}  // namespace tpp_fw_test

/// The codec of Raw: the bytes as they are.
template <> struct tpp::link::CodecFor<tpp_fw_test::Raw> {
  /// Copies the bytes out.
  static Result<std::size_t> encode(const tpp_fw_test::Raw& v, std::span<std::byte> out) {
    if (out.size() < v.size) {
      return Status::BufferTooSmall;
    }
    if (v.size != 0) {
      std::memcpy(out.data(), v.data, v.size);
    }
    return std::size_t{v.size};
  }
  /// Copies the bytes in.
  static Result<tpp_fw_test::Raw> decode(std::span<const std::byte> in) {
    tpp_fw_test::Raw v;
    if (in.size() > sizeof v.data) {
      return Status::InvalidArgument;
    }
    if (!in.empty()) {
      std::memcpy(v.data, in.data(), in.size());
    }
    v.size = static_cast<std::uint32_t>(in.size());
    return v;
  }
};

namespace tpp_fw_test {

/// The link of a device with the claim: a claim reply must fit.
inline constexpr tpp::link::Limits kClaimLimits{.max_packet = 244,
                                                .mtu = 244,
                                                .channels = fwtest_table::kChannelsNeeded,
                                                .max_message = tpp::fw::kClaimMaxMessage,
                                                .rx_slots = 1,
                                                .tx_slots = 1,
                                                .max_calls = 2,
                                                .handlers = fwtest_table::kHandlersNeeded,
                                                .stream_window = 0,
                                                .parked = 2};

/// The device with the claim, and the host.
struct ClaimRig {
  tpp::link::memory::Wire<244> wire;  ///< The wire.
  /// The memory of the device's link.
  tpp::link::Storage<kClaimLimits> memory;
  tpp::fw::Runner runner;                               ///< The runner.
  LampDevice app;                                       ///< The application.
  tpp::fw::Store store;                                 ///< The store.
  tpp::fw::Claim claim{store, app.parts.button};        ///< The claim.
  tpp::link::Connection device;                         ///< The device's link.
  Host host;                                            ///< The host.
  tpp::link::Call call;                                 ///< The claim in flight.
  bool done = false;                                    ///< The command has ended.
  tpp::link::Rpc status = tpp::link::Rpc::Unavailable;  ///< How the call ended.
  Raw reply;                                            ///< Its reply.
  std::uint64_t now = 1000;                             ///< The clock.

  /// Wires, boots, opens the link, binds and starts, as an entry does. False when a step
  /// failed.
  bool Start() {
    if (!wire.status() || !app.wire(runner)) {
      return false;
    }
    runner.claim_by(claim);
    if (!runner.boot(now)) {
      return false;
    }
    auto made = tpp::link::memory::Connect(memory, wire.a(), fwtest::v1::LinkConfig());
    if (!made) {
      return false;
    }
    device = made.value();
    return app.bind(device, runner) && tpp::fw::ServeClaim(device, claim, runner) &&
           runner.start(now) && host.Start(wire.b());
  }
  /// One millisecond on both sides, until until() or ms have passed.
  template <class F> bool Run(const F& until, std::uint32_t ms = 60000) {
    for (std::uint32_t i = 0; i < ms && !until(); ++i, ++now) {
      runner.run_due(now);
      host.pump(now);
    }
    return until();
  }
  /// Runs for ms milliseconds.
  void For(std::uint32_t ms) {
    (void)Run([] { return false; }, ms);
  }
  /// Runs until the session is open.
  bool Open() {
    return Run([this] { return host.opened; }) && (For(50), true);
  }
  /// Sends an ExecuteCommandRequest of these bytes; false when it could not go.
  bool Send(std::initializer_list<int> bytes) {
    Raw q;
    for (const int b : bytes) {
      q.data[q.size++] = static_cast<std::uint8_t>(b);
    }
    done = false;
    constexpr tpp::link::Method<Raw, Raw> kMethod{
        .id = tpp::fw::kExecuteCommandId, .channel = tpp::fw::kExecuteCommandChannel};
    auto c = host.conn()->call(
        kMethod, q, 5000,
        [this](const tpp::link::Outcome<Raw>& o) {
          done = true;
          status = o.status;
          reply = o.value;
        },
        now);
    if (c) {
      call = std::move(c.value());
    }
    return c.ok();
  }
  /// Sends bytes and waits for the end; how the call ended.
  tpp::link::Rpc Ask(std::initializer_list<int> bytes) {
    return Send(bytes) && Run([this] { return done; }) ? status : tpp::link::Rpc::Unknown;
  }
  /// Sends a claim: the member 18 with an empty message.
  bool SendClaim() {
    return Send({0x92, 0x01, 0x00});
  }
  /// Claims and waits: the status inside the reply (google.rpc.Code), or 100 when the
  /// call failed or the reply is no claim reply.
  int Claim() {
    if (Ask({0x92, 0x01, 0x00}) != tpp::link::Rpc::Ok || reply.size < 3 ||
        reply.data[0] != 0x92 || reply.data[1] != 0x01 ||
        reply.data[2] != reply.size - 3) {
      return 100;
    }
    return reply.size > 4 && reply.data[3] == 0x08 ? reply.data[4] : 0;
  }
  /// The text of the last claim reply.
  std::string Text() const {
    const std::uint32_t at = reply.size > 4 && reply.data[3] == 0x08 ? 5 : 3;
    return reply.size > at + 2 && reply.data[at] == 0x12
               ? std::string(reinterpret_cast<const char*>(reply.data) + at + 2,
                             reply.data[at + 1])
               : std::string();
  }
  /// Calls Switch and waits; how it ended.
  tpp::link::Rpc Switch(bool on) {
    return host.switch_lamp(on, now) && Run([this] { return host.answer.done; })
               ? host.answer.status
               : tpp::link::Rpc::Unknown;
  }
  /// Closes both ends before the wire goes.
  ~ClaimRig() {
    call = tpp::link::Call{};
    host.Close();
    device.close();
  }
};

/// A started device with an open session.
inline std::unique_ptr<ClaimRig> Up() {
  auto r = std::make_unique<ClaimRig>();
  EXPECT_TRUE(r->Start() && r->Open());
  return r;
}

}  // namespace tpp_fw_test

#endif  // TPP_FIRMWARE_TESTS_CLAIM_RIG_HPP_
