// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/streams/double.cc Both streams (spec.md section 7.7): the app
 * sends the numbers 1 to 40 as items and closes its stream; the device sends each one
 * back doubled as a reply item, and finishes the call when the stream is closed. Two
 * links over a wire in memory, on a clock that the program moves. Run it: bazelisk run
 * //link/examples:streams_double. @ingroup link_examples */
#include <cstdio>

#include "link/examples/streams/contract.hpp"

namespace {

using namespace tpp::link;
using namespace streams;

constinit Storage<kLimits> g_device, g_app;

}  // namespace

/// The app streams 40 numbers and the device answers each one doubled; 0 when all came in
/// order.
int main() {
  memory::Wire<244> wire;
  Result<Connection> made_device = memory::Connect(g_device, wire.a(), kConfig);
  Result<Connection> made_app = memory::Connect(g_app, wire.b(), kConfig);
  if (!wire.status() || !made_device || !made_app) {
    return 1;
  }
  Connection device = made_device.value(), app = made_app.value();

  // The device keeps nothing per call, so it has nothing to free at Step::Ended (a call
  // that was cancelled, expired or lost). It answers each item with an item; Busy means
  // "send it again" (no credit yet), and the end becomes the reply.
  const Status served =
      device->serve(kDouble, [](Incoming<Number>& in, StreamReply<Number> out) -> Status {
        if (in.step == Step::Item) {
          return out.send(Number{in.value->value * 2}).ok() ? Status(Status::Ok)
                                                            : Status(Status::Busy);
        }
        return in.step == Step::End ? out.finish() : Status(Status::Ok);
      });
  if (!served) {
    return 1;
  }

  std::uint64_t now = 1000;
  if (!Drive(device, app, now, [&app] { return app->state() == State::Open; })) {
    return 1;
  }
  std::uint32_t received = 0, in_order = 0;
  Rpc end = Rpc::Unknown;
  bool done = false;
  Result<RequestStreamCall<Number>> call = app->call(
      kDouble, 20000,
      [&received, &in_order](Incoming<Number>& in) {
        in_order += in.value->value == 2 * ++received ? 1 : 0;
      },
      [&end, &done](Rpc r) { end = r, done = true; }, now);
  if (!call) {
    return 1;
  }
  std::uint32_t next = 1;
  bool ended = false;
  const bool finished = Drive(device, app, now, [&] {
    if (next <= 40 && call.value().send(Number{next}, now)) {
      ++next;
    }
    if (next > 40 && !ended) {
      ended = call.value().end(now).ok();
    }
    return done;
  });
  std::printf("received %u doubled numbers, %u in order\n",
              static_cast<unsigned>(received), static_cast<unsigned>(in_order));
  app.close();  // before the wire goes: a Storage that is still in use at exit would say
                // goodbye over it
  device.close();
  return finished && end == Rpc::Ok && received == 40 && in_order == 40 ? 0 : 1;
}
