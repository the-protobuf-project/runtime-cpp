// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/streams/sum.cc A request stream and one reply (spec.md
 * section 7.7): the app sends the numbers 1 to 100 as items, then closes the stream with
 * an end, and the device replies once with their sum. Two links over a wire in memory, on
 * a clock that the program moves. Run it: bazelisk run //link/examples:streams_sum.
 * @ingroup link_examples */
#include <cstdio>

#include "link/examples/streams/contract.hpp"

namespace {

using namespace tpp::link;
using namespace streams;

constinit Storage<kLimits> g_device, g_app;

}  // namespace

/// The app streams numbers and the device answers their sum when the stream ends; 0 when
/// it is right.
int main() {
  memory::Wire<244> wire;
  Result<Connection> made_device = memory::Connect(g_device, wire.a(), kConfig);
  Result<Connection> made_app = memory::Connect(g_app, wire.b(), kConfig);
  if (!wire.status() || !made_device || !made_app) {
    return 1;
  }
  Connection device = made_device.value(), app = made_app.value();

  // The device: adds every item, and replies when the caller closes the stream. The layer
  // consumes each item that the handler returned Ok for.
  std::uint32_t total = 0;
  const Status served =
      device->serve(kSum, [&total](Incoming<Number>& in, Reply<Number> reply) -> Status {
        if (in.step == Step::Start || in.step == Step::Ended) {
          total = 0;  // the sum belongs to one call: a call that ended without a reply
                      // leaves none behind
        }
        if (in.step == Step::Item) {
          total += in.value->value;
        }
        return in.step == Step::End
                   ? reply.ok(Number{total})
                   : Status(Status::Ok);  // WouldBlock: the layer runs the end again when
                                          // there is room
      });
  if (!served) {
    return 1;
  }

  // The app: once the session is open, starts the call, then sends an item each
  // millisecond until a send is refused and waits for ready() to say that it can try
  // again.
  std::uint64_t now = 1000;
  if (!Drive(device, app, now, [&app] { return app->state() == State::Open; })) {
    return 1;
  }
  std::uint32_t answer = 0;
  bool done = false;
  Result<RequestStreamCall<Number>> call = app->call(
      kSum, 5000,
      [&answer, &done](const Outcome<Number>& o) {
        answer = o.ok() ? o.value.value : 0, done = true;
      },
      now);
  if (!call) {
    return 1;
  }
  std::uint32_t next = 1;
  bool ended = false, waiting = false;
  const bool finished = Drive(device, app, now, [&] {
    if (waiting && call.value().ready()) {
      waiting = false;  // a refused send is tried again only when the link says so
    }
    if (waiting) {
      return done;
    }
    if (next <= 100) {
      const Status sent = call.value().send(Number{next}, now);
      if (sent.ok()) {
        ++next;
      }
      waiting = sent == Status::WouldBlock;  // no credit yet, or the channel is busy
    } else if (!ended) {
      const Status closed = call.value().end(now);
      ended = closed.ok();
      waiting = closed == Status::WouldBlock;
    }
    return done;
  });
  std::printf("sum of 1..100: %u\n", static_cast<unsigned>(answer));
  app.close();  // before the wire goes: a Storage that is still in use at exit would say
                // goodbye over it
  device.close();
  return finished && answer == 5050 && total == 5050 ? 0 : 1;
}
