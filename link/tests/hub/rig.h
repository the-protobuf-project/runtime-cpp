// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/hub/rig.h The rig of the hub tests: hand-written services that implement tpp_link_hub_ops, and write down what the hub did to them. @ingroup link_tests */
#ifndef TPP_TESTS_HUB_RIG_H_
#define TPP_TESTS_HUB_RIG_H_

#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "tpp/link_hub.h"

namespace hubtest {

/// The codec list of the test table.
inline constexpr std::uint8_t kCodecs[1] = {TPP_LINK_CODEC_PROTOBUF};
/// The prefix digests d(0)..d(7) of the test table: the core compares the numbers, it does not recompute the chain.
inline constexpr std::uint32_t kPrefix[8] = {0, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77};

/// A table of count entries (the ids 32 to 31 + count); the digests are the arguments.
inline tpp_link_table Table(std::uint32_t count = 6, std::uint32_t names = 0x66, std::uint32_t schema = 0xa5a5) {
  tpp_link_table t = {};
  t.struct_size = sizeof t;
  t.names_count = count;
  t.names_digest = names;
  t.schema_digest = schema;
  t.channels_needed = 3;
  t.prefix_digests = kPrefix;
  t.codecs = kCodecs;
  t.codecs_len = 1;
  return t;
}

/// A configuration as an application writes it: the head, and nothing the hub is to write.
inline tpp_link_config Cfg() {
  tpp_link_config c = {};
  c.struct_size = sizeof c;
  c.abi_version = TPP_LINK_ABI_VERSION;
  c.channels = 3;
  return c;
}

/// What happened, in order, as "who:what".
using Log = std::vector<std::string>;

/// What a test service answers and what the hub did to it.
struct Model {
  std::string name;                                            ///< Its name in the log.
  std::set<std::uint32_t> messages, requests;                  ///< The ids it owns.
  std::set<std::uint32_t> callee, caller;                      ///< The calls its slots hold, as callee and as caller.
  std::int32_t answer = TPP_LINK_OK;                           ///< What it answers for something it owns.
  std::int32_t poll_result = 0;                                ///< What its poll returns.
  std::vector<std::uint32_t> asked, got;                       ///< The ids and call ids it was asked about, and those it owned.
  std::vector<std::pair<std::uint32_t, std::int32_t>> events;  ///< The events it saw: code and arg.
  int polls = 0;                                               ///< How often its poll ran.
  int ended = 0;                                               ///< How many served calls it ended (a session lost, a call cancelled or expired).
  Log* log = nullptr;                                          ///< The shared log, or none.
};

/// The service object: the node of the hub first, so that the address the hub passes is this object.
struct Svc {
  tpp_link_hub_node node;  ///< Zero before attach.
  Model* model;            ///< What it does.
};

/// The model behind the address that the hub passes to an operation.
inline Model& Of(void* svc) {
  return *static_cast<Svc*>(svc)->model;
}

/// The operations of a test service: each writes down what it was asked and answers from its model.
inline const tpp_link_hub_ops* Ops() {
  static const tpp_link_hub_ops ops = {
      [](void* s, const tpp_link_message* m) {
        Of(s).asked.push_back(m->id);
        if (Of(s).messages.count(m->id) == 0) {
          return TPP_LINK_E_UNKNOWN_ID;
        }
        Of(s).got.push_back(m->id);
        return Of(s).answer;
      },
      [](void* s, const tpp_link_request* r) {
        Of(s).asked.push_back(r->id);
        if (Of(s).requests.count(r->id) == 0) {
          return TPP_LINK_E_UNKNOWN_ID;
        }
        Of(s).got.push_back(r->call_id);
        return Of(s).answer;
      },
      [](void* s, const tpp_link_item* it) {
        Of(s).asked.push_back(it->call_id);
        if (Of(s).callee.count(it->call_id) == 0) {
          return TPP_LINK_E_NOT_FOUND;
        }
        Of(s).got.push_back(it->call_id);
        return Of(s).answer;
      },
      [](void* s, const tpp_link_item* it) {
        Of(s).asked.push_back(it->call_id);
        if (Of(s).caller.count(it->call_id) == 0) {
          return TPP_LINK_E_NOT_FOUND;
        }
        Of(s).got.push_back(it->call_id);
        return Of(s).answer;
      },
      [](void* s, std::uint32_t call_id) { return static_cast<std::int32_t>(Of(s).callee.count(call_id)); },
      [](void* s, const tpp_link_event* e) {
        Model& m = Of(s);
        m.events.emplace_back(e->code, e->arg);
        if (m.log != nullptr) {
          m.log->push_back(m.name + ":" + std::to_string(e->code));
        }
        if (e->code == TPP_LINK_EV_LOST) {  // what a generated service does: every served call still open ends, once
          m.ended += static_cast<int>(m.callee.size());
          m.callee.clear();
        } else if (e->code == TPP_LINK_EV_CALL_CANCELLED || e->code == TPP_LINK_EV_CALL_EXPIRED) {
          m.ended += static_cast<int>(m.callee.erase(static_cast<std::uint32_t>(e->arg)));
        }
      },
      [](void* s, std::uint64_t) {
        Of(s).polls++;
        return Of(s).poll_result;
      },
  };
  return &ops;
}

/// A service and its model; not movable, because the hub keeps the address of the node.
class Fake {
 public:
  /// Names the model and the shared log (may be null).
  explicit Fake(const char* name = "", Log* log = nullptr) : svc{{nullptr, nullptr}, &model} {
    model.name = name;
    model.log = log;
  }
  /// Not copyable: the hub points into it.
  Fake(const Fake&) = delete;
  /// Not assignable: the hub points into it.
  Fake& operator=(const Fake&) = delete;
  /// Attaches it with the test operations; the generated X_link_attach does this.
  std::int32_t Attach(tpp_link_hub& hub, const tpp_link_table& table, std::uint32_t window = 0) {
    return tpp_link_hub_attach(&hub, &svc.node, &table, Ops(), window);
  }
  /// True while the node is zero: it was never attached, or every attach was refused.
  bool Loose() const {
    return svc.node.ops == nullptr && svc.node.next == nullptr;
  }
  /// The object the hub knows.
  Svc svc;
  /// What it does.
  Model model;
};

/// A publish of id.
inline tpp_link_message Msg(std::uint32_t id) {
  tpp_link_message m = {};
  m.id = id;
  return m;
}
/// A request of id with a call id.
inline tpp_link_request Req(std::uint32_t id, std::uint32_t call_id = 1) {
  tpp_link_request r = {};
  r.id = id;
  r.call_id = call_id;
  return r;
}
/// An item (an ITEM or an RITEM) of a call.
inline tpp_link_item Item(std::uint32_t call_id) {
  tpp_link_item it = {};
  it.call_id = call_id;
  return it;
}
/// An event of the core.
inline tpp_link_event Event(std::uint32_t code, std::int32_t arg = 0) {
  tpp_link_event e = {};
  e.code = code;
  e.arg = arg;
  return e;
}

}  // namespace hubtest

#endif  // TPP_TESTS_HUB_RIG_H_
