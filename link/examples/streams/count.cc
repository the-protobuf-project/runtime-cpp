// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/streams/count.cc One request and a reply stream (spec.md
 * section 7.7): the app asks for 50 numbers, the device sends the numbers 1 to 50 as
 * reply items as its credit allows, then finishes the call. Two links over a wire in
 * memory, on a clock that the program moves. Run it: bazelisk run
 * //link/examples:streams_count. @ingroup link_examples */
#include <cstdio>
#include <optional>

#include "link/examples/streams/contract.hpp"

namespace {

using namespace tpp::link;
using namespace streams;

constinit Storage<kLimits> g_device, g_app;

// What the device keeps of the call it serves: the right to answer, and how far it got.
struct Serving {
  std::optional<StreamReply<Number>> out;  // set when the request arrives
  std::uint32_t wanted = 0, sent = 0;
  // Sends what the credit allows, then the reply. A send that answers WouldBlock is
  // followed by Step::Ready, which calls this again: no polling.
  void Pump() {
    while (out && sent < wanted && out->send(Number{sent + 1}).ok()) {
      ++sent;
    }
    if (out && sent == wanted && out->finish().ok()) {
      out.reset();
    }
  }
};

}  // namespace

/// The app asks for 50 numbers and the device streams them; 0 when all came in order.
int main() {
  memory::Wire<244> wire;
  Result<Connection> made_device = memory::Connect(g_device, wire.a(), kConfig);
  Result<Connection> made_app = memory::Connect(g_app, wire.b(), kConfig);
  if (!wire.status() || !made_device || !made_app) {
    return 1;
  }
  Connection device = made_device.value(), app = made_app.value();

  Serving serving;
  const Status served = device->serve(
      kCount, [&serving](Incoming<Number>& in, StreamReply<Number> out) -> Status {
        if (in.step == Step::Start) {
          serving.out = out, serving.wanted = in.value->value;
        }
        if (in.step == Step::Start || in.step == Step::Ready) {
          serving.Pump();  // the first items now; the rest each time that a refused send
                           // can be tried again
        }
        if (in.step == Step::Ended) {
          serving.out.reset();  // cancelled, expired or the session lost: the call is
                                // over, and no Ready follows
        }
        return Status::Ok;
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
  // The item handler runs for each reply item; the layer consumes it when the handler
  // returns, which lets the device send the next ones.
  const Result<Call> call = app->call(
      kCount, Number{50}, 5000,
      [&received, &in_order](Incoming<Number>& in) {
        in_order += in.value->value == ++received ? 1 : 0;
      },
      [&end, &done](Rpc r) { end = r, done = true; }, now);
  if (!call) {
    return 1;
  }
  const bool finished = Drive(device, app, now, [&done] { return done; });
  std::printf("received %u numbers, %u in order\n", static_cast<unsigned>(received),
              static_cast<unsigned>(in_order));
  app.close();  // before the wire goes: a Storage that is still in use at exit would say
                // goodbye over it
  device.close();
  return finished && end == Rpc::Ok && received == 50 && in_order == 50 ? 0 : 1;
}
