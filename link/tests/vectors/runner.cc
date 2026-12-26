// runner.cc: building the link from the "link" keys, the step loop and the failure bookkeeping of a link case.
#include "runner.h"

#include "names.h"

namespace linkvec {
namespace {

// The recorded results are the C function names in failure messages: a result as RESULT name and number.
std::string Result(std::int32_t v) {
  return ResultName(v) + "(" + std::to_string(v) + ")";
}

std::int32_t MessageThunk(void* user, const tpp_link_message* m) {
  return static_cast<Runner*>(user)->OnMessage(m);
}

std::int32_t RequestThunk(void* user, const tpp_link_request* r) {
  return static_cast<Runner*>(user)->OnRequest(r);
}

std::int32_t ItemThunk(void* user, const tpp_link_item* it) {
  return static_cast<Runner*>(user)->OnItem(it, true);
}

std::int32_t RitemThunk(void* user, const tpp_link_item* it) {
  return static_cast<Runner*>(user)->OnItem(it, false);
}

void EventThunk(void* user, const tpp_link_event* e) {
  static_cast<Runner*>(user)->OnEvent(e);
}

std::uint32_t NonceThunk(void* user) {
  return static_cast<Runner*>(user)->OnNonce();
}

}  // namespace

Runner::Runner(const std::string& path, const Case& c) : path_(path), case_(c) {
  for (const std::string& name : c.ignored) {
    std::uint32_t code = 0;
    if (LookupEvent(name, &code)) {
      ignored_.insert(code);
    }
  }
}

Runner::~Runner() {
  if (link_ != nullptr) {
    (void)tpp_link_deinit(link_);
  }
}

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
  cfg_.transport_flags = (k.boundaries ? TPP_LINK_T_BOUNDARIES : 0u) | (k.integrity ? TPP_LINK_T_INTEGRITY : 0u) |
                         (k.ordered ? TPP_LINK_T_ORDERED : 0u) | (k.reliable ? TPP_LINK_T_RELIABLE : 0u);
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

bool Runner::Setup() {
  BuildConfig();
  const std::uint32_t bytes = tpp_link_state_size(&cfg_);
  if (bytes == 0) {
    FailAt(case_.line, "tpp_link_state_size returned 0: the core calls this link configuration invalid");
    return false;
  }
  block_.assign(bytes / 8u + 1u, 0u);  // uint64_t elements: aligned to 8
  const std::int32_t rc = tpp_link_init(block_.data(), bytes, &cfg_, &link_);
  if (rc != TPP_LINK_OK || link_ == nullptr) {
    link_ = nullptr;
    FailAt(case_.line, "tpp_link_init: expected OK, actual " + Result(rc));
    return false;
  }
  return true;
}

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

void Runner::Exec(const Step& s) {
  switch (s.op) {
    case Op::kClock:
      DoClock(s);  // not a doing step: it enters nothing, so the record is not checked here but before the next step that does something
      return;
    case Op::kGotMessage: case Op::kGotRequest: case Op::kGotResult: case Op::kGotEvent: case Op::kGotItem: case Op::kGotRitem:
    case Op::kState: case Op::kCount: case Op::kDeadline:
      Check(s);
      return;
    default:
      CheckEmpty(s.line, s.text);  // the record must be empty before the next step that does something
      if (!failed_) {
        Do(s);
      }
  }
}

void Runner::FailAt(int line, const std::string& message) {
  if (failed_) {
    return;
  }
  failed_ = true;
  failure_.file = path_;
  failure_.name = case_.name;
  failure_.line = line;
  failure_.message = message;
  if (current_ != nullptr) {
    failure_.step = current_->text;
    failure_.via = current_->macro.empty() ? "" : "macro " + current_->macro + " run at line " + std::to_string(current_->run_line);
  }
}

void Runner::Fail(const std::string& message) {
  FailAt(current_ != nullptr ? current_->line : case_.end_line, message);
}

bool Runner::Expect(std::int32_t actual, std::int32_t expected, const char* what) {
  if (actual == expected) {
    return true;
  }
  Fail(std::string(what) + ": expected " + Result(expected) + ", actual " + Result(actual));
  return false;
}

bool Runner::CopyPayload(const std::uint8_t* p, std::uint32_t len, const char* what, Bytes* out) {
  out->clear();
  if (len == 0) {
    return true;
  }
  if (p == nullptr || len > (1u << 20)) {
    Fail(std::string(what) + ": payload_len " + std::to_string(len) + (p == nullptr ? " with a NULL payload" : " is not plausible"));
    return false;
  }
  out->assign(p, p + len);
  return true;
}

void Runner::CheckEmpty(int line, const std::string& before) {
  if (records_.empty() || failed_) {
    return;
  }
  std::string list;
  for (const Record& r : records_) {
    list += (list.empty() ? "" : "; ") + r.Describe();
  }
  FailAt(line, "callbacks not consumed by a 'got' before " + (before == "end" ? std::string("end") : "'" + before + "'") + ": " + list);
}

}  // namespace linkvec
