// The public ABI of api.md section 3: struct sizes and layout, constants that never change, the typed helpers.
#include <cstddef>
#include <cstdint>

#include "gtest/gtest.h"
#include "tests/support.h"
#include "tpp/link.h"
#include "tpp/link_transport.h"
#include "tpp/link_typed.h"

namespace {

constexpr bool k64 = sizeof(void*) == 8;

TEST(Abi, SizesMatchApiSection3) {
  EXPECT_EQ(sizeof(tpp_link_config), k64 ? 136U : 108U);
  EXPECT_EQ(sizeof(tpp_link_message), k64 ? 40U : 32U);
  EXPECT_EQ(sizeof(tpp_link_request), k64 ? 48U : 40U);
  EXPECT_EQ(sizeof(tpp_link_result), k64 ? 40U : 32U);
  EXPECT_EQ(sizeof(tpp_link_event), k64 ? 24U : 20U);
  EXPECT_EQ(sizeof(tpp_link_publish_args), k64 ? 48U : 36U);
  EXPECT_EQ(sizeof(tpp_link_call_args), k64 ? 48U : 36U);
  EXPECT_EQ(sizeof(tpp_link_peer_info), 48U);
  EXPECT_EQ(sizeof(tpp_link_counters), 152U);
  EXPECT_EQ(sizeof(tpp_link_transport_ops), k64 ? 40U : 28U);
  EXPECT_EQ(sizeof(tpp_link_codec), k64 ? 24U : 16U);
}

TEST(Abi, EveryStructStartsWithSizeAndVersion) {
  EXPECT_EQ(offsetof(tpp_link_config, struct_size), 0U);
  EXPECT_EQ(offsetof(tpp_link_config, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_message, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_request, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_result, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_event, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_publish_args, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_call_args, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_peer_info, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_counters, abi_version), 4U);
  EXPECT_EQ(offsetof(tpp_link_transport_ops, abi_version), 4U);
}

TEST(Abi, HeadMacroFillsSizeAndVersion) {
  const tpp_link_call_args a = {TPP_LINK_HEAD(tpp_link_call_args)};
  EXPECT_EQ(a.struct_size, sizeof(tpp_link_call_args));
  EXPECT_EQ(a.abi_version, TPP_LINK_ABI_VERSION);
  EXPECT_EQ(tpp_link_abi_version(), 0x00010000U);
}

TEST(Abi, ResultCodesNeverChange) {
  EXPECT_EQ(TPP_LINK_OK, 0);
  EXPECT_EQ(TPP_LINK_E_WOULD_BLOCK, -1);
  EXPECT_EQ(TPP_LINK_E_INVALID_ARGUMENT, -2);
  EXPECT_EQ(TPP_LINK_E_BUFFER_TOO_SMALL, -3);
  EXPECT_EQ(TPP_LINK_E_ABI_MISMATCH, -4);
  EXPECT_EQ(TPP_LINK_E_BAD_STATE, -5);
  EXPECT_EQ(TPP_LINK_E_NOT_OPEN, -6);
  EXPECT_EQ(TPP_LINK_E_UNKNOWN_ID, -7);
  EXPECT_EQ(TPP_LINK_E_TOO_LARGE, -8);
  EXPECT_EQ(TPP_LINK_E_NO_CODEC, -9);
  EXPECT_EQ(TPP_LINK_E_NOT_FOUND, -10);
  EXPECT_EQ(TPP_LINK_E_BUSY, -11);
  EXPECT_EQ(TPP_LINK_E_NO_HANDLER, -12);
  EXPECT_EQ(TPP_LINK_E_UNSUPPORTED, -13);
}

TEST(Abi, ConstantsNeverChange) {
  EXPECT_EQ(TPP_LINK_T_BOUNDARIES, 1U);
  EXPECT_EQ(TPP_LINK_T_INTEGRITY, 2U);
  EXPECT_EQ(TPP_LINK_T_ORDERED, 4U);
  EXPECT_EQ(TPP_LINK_T_RELIABLE, 8U);
  EXPECT_EQ(TPP_LINK_PUB_ACK, 1U);
  EXPECT_EQ(TPP_LINK_STATE_OPEN, 3);
  EXPECT_EQ(TPP_LINK_FIRST_ID, 32);
  EXPECT_EQ(TPP_LINK_MAX_CHANNELS, 16);
  EXPECT_EQ(TPP_LINK_ALIGN, 8U);
  EXPECT_EQ(TPP_LINK_NO_DEADLINE, UINT64_MAX);
  EXPECT_EQ(TPP_LINK_STATUS_UNAVAILABLE, 14);
  EXPECT_EQ(TPP_LINK_EV_CALL_EXPIRED, 10);
  EXPECT_EQ(TPP_LINK_LOST_SETUP_TIMEOUT, 5);
  EXPECT_EQ(TPP_LINK_CODEC_JSON, 5);
}

struct Reading {
  std::uint32_t centi_c;
};

std::int32_t EncodeReading(const void* m, std::uint8_t* out, std::uint32_t cap, std::uint32_t* len) {
  const auto* r = static_cast<const Reading*>(m);
  if (cap < 4U) {
    return TPP_LINK_E_BUFFER_TOO_SMALL;
  }
  for (std::uint32_t i = 0; i < 4U; ++i) {
    out[i] = static_cast<std::uint8_t>(r->centi_c >> (8U * i));
  }
  *len = 4U;
  return TPP_LINK_OK;
}

std::int32_t FailingEncode(const void*, std::uint8_t*, std::uint32_t, std::uint32_t*) {
  return TPP_LINK_E_TOO_LARGE;
}

TEST(Typed, ChecksTheCodecAndTheScratchBeforeTheCall) {
  tpp_test::Link link;
  ASSERT_TRUE(link.ok());
  const tpp_link_codec good = {EncodeReading, nullptr, 4U, 0U};
  const tpp_link_codec bad = {FailingEncode, nullptr, 4U, 0U};
  const Reading r = {2150U};
  std::uint8_t scratch[8] = {};
  EXPECT_EQ(tpp_link_publish_msg(link.get(), 1, 32, 0, nullptr, &r, scratch, sizeof scratch, 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_link_publish_msg(link.get(), 1, 32, 0, &good, &r, scratch, 3, 0), TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(tpp_link_publish_msg(link.get(), 1, 32, 0, &bad, &r, scratch, sizeof scratch, 0), TPP_LINK_E_TOO_LARGE);
  // The encoder ran: the plain publish is reached and the core is still a stub.
  EXPECT_EQ(tpp_link_publish_msg(link.get(), 1, 32, 0, &good, &r, scratch, sizeof scratch, 0), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(scratch[0], 0x66U);  // 2150 = 0x866
  EXPECT_EQ(scratch[1], 0x08U);
}

TEST(Typed, CallAndReplyReachTheCore) {
  tpp_test::Link link;
  ASSERT_TRUE(link.ok());
  const tpp_link_codec good = {EncodeReading, nullptr, 4U, 0U};
  const Reading r = {1U};
  std::uint8_t scratch[8] = {};
  std::uint32_t call_id = 0;
  EXPECT_EQ(tpp_link_call_msg(link.get(), 2, 33, 1000, &good, &r, scratch, sizeof scratch, nullptr, nullptr, &call_id, 0),
            TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_link_call_msg(link.get(), 2, 33, 0, &good, &r, scratch, sizeof scratch, nullptr, nullptr, &call_id, 0),
            TPP_LINK_E_INVALID_ARGUMENT);  // a deadline of 0 is refused by the argument checks
  EXPECT_EQ(tpp_link_reply_msg(link.get(), 1, 0, nullptr, nullptr, nullptr, 0, 0), TPP_LINK_E_UNSUPPORTED);
  EXPECT_EQ(tpp_link_reply_msg(link.get(), 1, 0, &good, &r, scratch, sizeof scratch, 0), TPP_LINK_E_UNSUPPORTED);
}

}  // namespace
