// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/stream_sim_device.hpp The device side of Sim
 * (stream_sim.hpp): the table of served calls and the three handlers. @ingroup link_tests
 */
#ifndef TPP_TESTS_BADLINK_STREAM_SIM_DEVICE_HPP_
#define TPP_TESTS_BADLINK_STREAM_SIM_DEVICE_HPP_

namespace badstream {

/// The definition of Sim::Find (documented in stream_sim.hpp).
template <Limits L> typename Sim<L>::Served* Sim<L>::Find(std::uint32_t id) {
  for (Served& s : sv_) {
    if (s.used && s.call_id == id) {
      return &s;
    }
  }
  return nullptr;
}

/// The definition of Sim::Make (documented in stream_sim.hpp).
template <Limits L> typename Sim<L>::Served* Sim<L>::Make(std::uint32_t id) {
  Served* s = Find(id);
  for (Served& t : sv_) {
    s = s == nullptr && !t.used ? &t : s;
  }
  if (s == nullptr) {
    s = &sv_[turn_++ % 8];
  }
  *s = Served{};
  s->used = true, s->call_id = id;
  return s;
}

/// The definition of Sim::Serve (documented in stream_sim.hpp).
template <Limits L> bool Sim<L>::Serve() {
  Link<L>& l = dev_->link();
  // A request stream and one reply: every item must be the next; the end is answered with
  // the count.
  const Status a = l.serve(kSum, [this](Incoming<Item>& in, Reply<Item> r) -> Status {
    Served* s = in.step == Step::Start ? Make(in.call_id) : Find(in.call_id);
    if (s == nullptr) {
      return Fail("sum: a step of a call that never started", in.call_id, 0),
             Status(Status::Ok);
    }
    if (in.step == Step::Item) {
      if (in.value->n != s->next) {
        Fail("sum: item out of order or repeated", s->next, in.value->n);
      }
      ++s->next, ++tally.req_items;
    }
    if (in.step == Step::Ended) {
      return s->used = false,
             Status(Status::Ok);  // cancelled, expired or lost: the call is over
    }
    if (in.step == Step::Failed) {
      return r.fail(in.status);
    }
    if (in.step != Step::End) {
      return Status::Ok;
    }
    const Status st = r.ok(Item{s->next - 1});
    s->used = !st.ok();  // a reply with no room is tried again at the next CAN_SEND
    return st;
  });
  // One request and a reply stream: the items 1..n as the credit allows (Tick), then the
  // reply.
  const Status b =
      l.serve(kCount, [this](Incoming<Item>& in, StreamReply<Item> out) -> Status {
        if (in.step == Step::Start) {
          Served* s = Make(in.call_id);
          s->out = out, s->wanted = in.value->n;
        } else if (in.step == Step::Failed) {
          return out.fail(in.status);
        } else if (in.step == Step::Ended) {
          if (Served* s = Find(in.call_id)) {
            s->used = false;
          }
        }
        return Status::Ok;
      });
  // Both streams: every item comes back doubled; Busy asks the app to send the item again
  // when there is no credit.
  const Status c =
      l.serve(kBoth, [this](Incoming<Item>& in, StreamReply<Item> out) -> Status {
        Served* s = in.step == Step::Start ? Make(in.call_id) : Find(in.call_id);
        if (s == nullptr) {
          return Fail("both: a step of a call that never started", in.call_id, 0),
                 Status(Status::Ok);
        }
        if (in.step == Step::Ended) {
          return s->used = false, Status(Status::Ok);
        }
        if (in.step == Step::Failed) {
          return out.fail(in.status);
        }
        if (in.step == Step::End) {
          return out.finish();
        }
        if (in.step != Step::Item) {
          return Status::Ok;
        }
        if (in.value->n != s->next) {
          Fail("both: item out of order or repeated", s->next, in.value->n);
        }
        const Status st = out.send(Item{in.value->n * 2});
        if (!st.ok()) {
          return st == Status::WouldBlock ? Status(Status::Busy) : Status(Status::Ok);
        }
        ++s->next, ++tally.req_items;
        return Status::Ok;
      });
  return a.ok() && b.ok() && c.ok();
}

}  // namespace badstream

#endif  // TPP_TESTS_BADLINK_STREAM_SIM_DEVICE_HPP_
