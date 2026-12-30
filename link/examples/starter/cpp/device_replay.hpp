// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/cpp/device_replay.hpp The ReplayReadings member of the
 * device of the starter in C++ (device.hpp): its steps and the pump that sends the
 * readings, the behaviour of
 * ../device_replay.c. device.hpp includes this file after the class, so either header may
 * be included first. @ingroup link_examples */
#ifndef STARTER_CPP_DEVICE_REPLAY_HPP_
#define STARTER_CPP_DEVICE_REPLAY_HPP_

#include <algorithm>
#include <cstdint>

#include "device.hpp"

namespace starter {

/// ReplayReadings, all the steps: Start (count 1 to 60, one at a time, copied oldest
/// first, sends what the credit allows), Ready (the credit is back: the rest; no timer),
/// Failed and Ended.
inline tpp::link::Status Device::OnReplay(
    tpp::link::Incoming<ReplayReadingsRequest>& in,
    tpp::link::StreamReply<ReplayReadingsResponse> out) {
  using tpp::link::Step;
  if (in.step == Step::Failed) {  // a reply item or a grant failed for the host: the call
                                  // ends with that status
    (void)out.fail(in.status == tpp::link::Rpc::Ok ? tpp::link::Rpc::Internal
                                                   : in.status);
    replay_.active = false;
    Say(Note::Kind::ReplayEnded, static_cast<std::int64_t>(in.status));
  } else if (in.step == Step::Ended) {  // cancelled, deadline passed or session lost:
                                        // free the state, or every later request is Busy
    replay_.active = false;
    Say(Note::Kind::ReplayEnded, static_cast<std::int64_t>(in.status));
  } else if (in.step == Step::Start) {
    const std::int32_t count = in.value->count;
    if (count < 1 ||
        count > static_cast<std::int32_t>(kRing)) {  // the proto says 1 to 60
      if (!out.fail(tpp::link::Rpc::InvalidArgument)) {
        return tpp::link::Status::Busy;
      }
      Say(Note::Kind::ReplayRefused, count);
      return tpp::link::Status::Ok;
    }
    if (replay_.active) {
      return tpp::link::Status::Busy;  // one at a time: the host sends the request again
    }
    const std::uint32_t held = std::min(total_, kRing),
                        n = std::min(static_cast<std::uint32_t>(count), held);
    for (std::uint32_t i = 0; i < n; ++i) {
      replay_.items[i] = ring_[(total_ - n + i) % kRing];
    }
    replay_.out = out;
    replay_.at = 0;
    replay_.end = n;
    replay_.active = true;
    Say(Note::Kind::ReplayStarted, count, n);
    ReplayPump();
  } else if (in.step == Step::Ready && replay_.active) {
    ReplayPump();
  }
  return tpp::link::Status::Ok;
}

/// Sends the items of the replay until the host has no room (WouldBlock: Step::Ready goes
/// on), then ends the call with Ok; a finish that finds no room is told by Step::Ready
/// too. NotFound is the end of the call.
inline void Device::ReplayPump() {
  tpp::link::Status st;
  while (replay_.at < replay_.end &&
         (st = replay_.out.send(ReplayReadingsResponse{
              .has_reading = true, .reading = replay_.items[replay_.at]}))) {
    ++replay_.at;
  }
  if (replay_.at == replay_.end) {
    st = replay_.out.finish();
  }
  if (st) {
    Say(Note::Kind::ReplayFinished, replay_.end);
  }
  if (st == tpp::link::Status::WouldBlock || st == tpp::link::Status::Busy) {
    return;
  }
  if (!st && st != tpp::link::Status::NotFound) {
    (void)replay_.out.fail(tpp::link::Rpc::Internal);
  }
  replay_.active = false;
}

}  // namespace starter

#endif  // STARTER_CPP_DEVICE_REPLAY_HPP_
