// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_strm.cc runner_strm.cc: the steps of streaming
 * calls (vectors.md section 2, "Streaming calls"): each maps to one call of the C API.
 * @ingroup link_tests */
#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/parser/names.h"
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {

/// The steps of streaming calls: item, end, ritem, consume, on_item.
void Runner::DoStream(const Step& s) {
  static const std::uint8_t kNone[1] = {
      0};  // the pointer given for an empty payload: never NULL, never read
  const Bytes p = s.Data("payload");
  const std::uint8_t* data = p.empty() ? kNone : p.data();
  const std::uint32_t len = static_cast<std::uint32_t>(p.size());
  const std::uint32_t call = static_cast<std::uint32_t>(s.Num("call"));
  std::int32_t want = 0;
  (void)(s.op == Op::kOnItem ? LookupHandlerResult(s.result, &want)
                             : LookupResult(s.result, &want));
  switch (s.op) {
    case Op::kItem:
      Expect(tpp_link_send_item(link_, call, data, len, now_), want,
             "tpp_link_send_item");
      return;
    case Op::kRitem:
      Expect(tpp_link_send_ritem(link_, call, data, len, now_), want,
             "tpp_link_send_ritem");
      return;
    case Op::kEnd:
      Expect(tpp_link_end(link_, call, now_), want, "tpp_link_end");
      return;
    case Op::kConsume: {
      const std::uint32_t side =
          *s.Find("side") == "caller" ? TPP_LINK_SIDE_CALLER : TPP_LINK_SIDE_CALLEE;
      Expect(tpp_link_consume(link_, side, call, static_cast<std::uint32_t>(s.Num("n")),
                              now_),
             want, "tpp_link_consume");
      return;
    }
    default:
      item_result_ = want;
      return;  // on_item
  }
}

}  // namespace linkvec
