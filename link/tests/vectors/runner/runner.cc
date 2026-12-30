// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner.cc runner.cc: building the link from the "link"
 * keys and the step loop of a link case (the failure bookkeeping is in runner_fail.cc).
 * @ingroup link_tests */
#include "link/tests/vectors/runner/runner.h"

#include "link/tests/vectors/parser/names.h"

namespace linkvec {
namespace {

// The recorded results are the C function names in failure messages: a result as RESULT
// name and number.
std::string Result(std::int32_t v) {
  return ResultName(v) + "(" + std::to_string(v) + ")";
}

/// Link message callback: hands it to the Runner.
std::int32_t MessageThunk(void* user, const tpp_link_message* m) {
  return static_cast<Runner*>(user)->OnMessage(m);
}

/// Link request callback: hands it to the Runner.
std::int32_t RequestThunk(void* user, const tpp_link_request* r) {
  return static_cast<Runner*>(user)->OnRequest(r);
}

/// Link item callback (of a request stream): hands it to the Runner.
std::int32_t ItemThunk(void* user, const tpp_link_item* it) {
  return static_cast<Runner*>(user)->OnItem(it, true);
}

/// Link reply item callback: hands it to the Runner.
std::int32_t RitemThunk(void* user, const tpp_link_item* it) {
  return static_cast<Runner*>(user)->OnItem(it, false);
}

/// Link event callback: hands it to the Runner.
void EventThunk(void* user, const tpp_link_event* e) {
  static_cast<Runner*>(user)->OnEvent(e);
}

/// Link nonce source: asks the Runner, which gives the vector's nonces.
std::uint32_t NonceThunk(void* user) {
  return static_cast<Runner*>(user)->OnNonce();
}

}  // namespace

/// Prepares a run of c (a link case of the file at path) and the events it ignores;
/// nothing enters the core yet.
Runner::Runner(const std::string& path, const Case& c) : path_(path), case_(c) {
  for (const std::string& name : c.ignored) {
    std::uint32_t code = 0;
    if (LookupEvent(name, &code)) {
      ignored_.insert(code);
    }
  }
}

/// Gives the link back.
Runner::~Runner() {
  if (link_ != nullptr) {
    (void)tpp_link_deinit(link_);
  }
}

/// Fills cfg_ from the "link" keys of the case.
void Runner::BuildConfig() {
  const LinkKeys& k = case_.link;
  codecs_ = k.codecs;
  cfg_ = tpp_link_config();
  cfg_.struct_size = sizeof(cfg_);
  cfg_.abi_version = TPP_LINK_ABI_VERSION;
  cfg_.names_prefix_digests = k.digests.empty() ? nullptr : k.digests.data();
  cfg_.codecs = codecs_.data();
  cfg_.user = this;
  cfg_.on_message = &MessageThunk;
  cfg_.on_request = &RequestThunk;
  cfg_.on_event = &EventThunk;
  cfg_.nonce = &NonceThunk;
  cfg_.transport_flags = (k.boundaries ? TPP_LINK_T_BOUNDARIES : 0u) |
                         (k.integrity ? TPP_LINK_T_INTEGRITY : 0u) |
                         (k.ordered ? TPP_LINK_T_ORDERED : 0u) |
                         (k.reliable ? TPP_LINK_T_RELIABLE : 0u);
  cfg_.max_packet = k.max_packet;
  cfg_.mtu = k.mtu;
  cfg_.channels = k.channels;
  cfg_.max_message = k.max_message;
  cfg_.rx_slots = k.rx_slots;
  cfg_.tx_slots = k.tx_slots;
  cfg_.max_calls = k.max_calls;
  cfg_.frag_window = k.frag_window;
  cfg_.ack_timeout_ms = k.ack_timeout;
  cfg_.retries = k.retries;
  cfg_.reassembly_timeout_ms = k.reassembly_timeout;
  cfg_.setup_timeout_ms = k.setup_timeout;
  cfg_.names_count = k.names;
  cfg_.names_digest = k.digests.empty() ? 0u : k.digests.back();
  cfg_.schema_digest = k.schema;
  cfg_.codecs_len = static_cast<std::uint32_t>(codecs_.size());
  cfg_.stream_window = static_cast<std::uint8_t>(k.stream_window);
  cfg_.on_item = &ItemThunk;
  cfg_.on_ritem = &RitemThunk;
  max_mtu_ = k.mtu;
}

/// Builds the configuration, asks for the state size and calls tpp_link_init; false (and
/// a failure) when it cannot.
bool Runner::Setup() {
  BuildConfig();
  const std::uint32_t bytes = tpp_link_state_size(&cfg_);
  if (bytes == 0) {
    FailAt(
        case_.line,
        "tpp_link_state_size returned 0: the core calls this link configuration invalid");
    return false;
  }
  block_.assign(bytes / 8u + 1u, 0u);  // uint64_t elements: aligned to 8
  const std::int32_t rc = tpp_link_init(block_.data(), bytes, &cfg_, &link_);
  if (rc != TPP_LINK_OK || link_ == nullptr) {
    link_ = nullptr;
    FailAt(case_.line, "tpp_link_init: expected OK, actual " + Result(rc));
    return false;
  }
  return SetupSecurity();  // a required side: the crypto interface and the keys of the
                           // case
}

/// Runs the case; true when every step passed and the record is empty at "end", else
/// *failure says where and why.
bool Runner::Run(Failure* failure) {
  *failure = Failure();
  failure_ = Failure();
  if (Setup()) {
    for (const Step& s : case_.steps) {
      current_ = &s;
      Exec(s);
      if (failed_) {
        break;
      }
    }
    current_ = nullptr;
    if (!failed_) {
      CheckEmpty(case_.end_line, "end");
    }
  }
  if (failed_) {
    *failure = failure_;
  }
  return !failed_;
}

/// Runs one step: a checking step reads the core, any other step first needs an empty
/// record.
void Runner::Exec(const Step& s) {
  switch (s.op) {
    case Op::kEphemeral:
    case Op::kSendCounter:
      DoSecurity(s);  // they only set something for the next call that needs it: nothing
                      // enters the core
      return;
    case Op::kClock:
      DoClock(s);  // not a doing step: it enters nothing, so the record is not checked
                   // here but before the next step that does something
      return;
    case Op::kGotMessage:
    case Op::kGotRequest:
    case Op::kGotResult:
    case Op::kGotEvent:
    case Op::kGotItem:
    case Op::kGotRitem:
    case Op::kState:
    case Op::kCount:
    case Op::kDeadline:
      Check(s);
      return;
    default:
      CheckEmpty(
          s.line,
          s.text);  // the record must be empty before the next step that does something
      if (!failed_) {
        Do(s);
      }
  }
}

}  // namespace linkvec
