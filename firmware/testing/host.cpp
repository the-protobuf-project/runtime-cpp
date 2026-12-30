// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/testing/host.cpp host.cpp: the host of the tests. @ingroup fw_testing
 */
#include "host.hpp"

namespace tpp_fw_test {
namespace fv = fwtest::v1;

/// Closes the link and opens a new one over the same end; false when it failed.
bool Host::Reopen() {
  call_ = tpp::link::Call{};  // a handle of the old session must not cancel a call of the
                              // new one (same storage, same slot, same ids)
  conn_.close();
  service_.reset();
  opened = false;
  return Start(end_);
}

/// Opens the link over end and takes the service; false when any of it failed.
bool Host::Start(tpp::link::memory::End end) {
  end_ = end;
  const tpp::link::Config settings{.names = fwtest_table::kNames,
                                   .schema_digest = fwtest_table::kSchemaDigest,
                                   .codecs = {tpp::link::Codec::Protobuf}};
  auto made = tpp::link::memory::Use(store_, end, settings);
  if (!made) {
    return false;
  }
  conn_ = made.value();
  service_.emplace(fv::link::Lamp::Use(conn_, fv::link::Lamp::Codecs{}));
  conn_->on_event([this](const tpp::link::Event& e) {
    opened = opened || e.code == tpp::link::Ev::Open;
  });
  return service_->status().ok();
}

/// Keeps what a call ended with in answer.
void Host::Take(const tpp::link::Outcome<fv::State>& o) {
  answer.done = true;
  answer.status = o.status;
  answer.on = o.value.on;
}

/// Calls Switch with on; the reply lands in answer.
tpp::link::Status Host::switch_lamp(bool on, std::uint64_t now) {
  answer = Answer{};
  auto c = service_.value().Switch().Call(
      fv::SwitchRequest{on}, [this](const tpp::link::Outcome<fv::State>& o) { Take(o); },
      now);
  if (c) {
    call_ = std::move(c.value());
  }
  return c.status();
}

/// Calls Get; the reply lands in answer.
tpp::link::Status Host::get(std::uint64_t now) {
  answer = Answer{};
  auto c = service_.value().Get().Call(
      fv::GetRequest{}, [this](const tpp::link::Outcome<fv::State>& o) { Take(o); }, now);
  if (c) {
    call_ = std::move(c.value());
  }
  return c.status();
}

/// Calls Dim with percent; the reply lands in answer.
tpp::link::Status Host::dim(std::uint32_t percent, std::uint64_t now) {
  answer = Answer{};
  auto c = service_.value().Dim().Call(
      fv::DimRequest{percent},
      [this](const tpp::link::Outcome<fv::State>& o) { Take(o); }, now);
  if (c) {
    call_ = std::move(c.value());
  }
  return c.status();
}

/// Calls Echo with size bytes; the reply lands in answer.
tpp::link::Status Host::echo(std::uint8_t size, std::uint64_t now) {
  answer = Answer{};
  fv::EchoRequest request;
  for (std::uint8_t i = 0; i < size && i < sizeof request.data; ++i) {
    request.data[i] = i;
  }
  request.size = size;
  auto c = service_.value().Echo().Call(
      request,
      [this](const tpp::link::Outcome<fv::EchoRequest>& o) {
        answer.done = true;
        answer.status = o.status;
        answer.echoed = o.value.size;
      },
      now);
  if (c) {
    call_ = std::move(c.value());
  }
  return c.status();
}

/// Calls an id that is not in the table, which the link refuses before anything is sent.
tpp::link::Status Host::call_unknown_id(std::uint64_t now) {
  answer = Answer{};
  constexpr tpp::link::Method<fv::GetRequest, fv::State> kNoSuchMethod{.id = 99,
                                                                       .channel = 2};
  auto c = conn_->call(
      kNoSuchMethod, fv::GetRequest{}, 1000,
      [this](const tpp::link::Outcome<fv::State>& o) { Take(o); }, now);
  if (c) {
    call_ = std::move(c.value());
  }
  return c.status();
}

/// Calls Switch with an Echo payload, which the device cannot decode.
tpp::link::Status Host::call_malformed(std::uint64_t now) {
  answer = Answer{};
  constexpr tpp::link::Method<fv::EchoRequest, fv::State> kWrongType{
      .id = fv::link::kSwitch.id, .channel = fv::link::kSwitch.channel};
  fv::EchoRequest request;
  request.size = 5;
  auto c = conn_->call(
      kWrongType, request, 1000,
      [this](const tpp::link::Outcome<fv::State>& o) { Take(o); }, now);
  if (c) {
    call_ = std::move(c.value());
  }
  return c.status();
}

}  // namespace tpp_fw_test
