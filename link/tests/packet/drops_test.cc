// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/packet/drops_test.cc Every drop reason of spec.md section 3.6 that the parser names, and the order of section 3.5 steps 2 and 5. @ingroup link_tests */
#include <cstdint>

#include "gtest/gtest.h"
#include "link/tests/packet/pkt.h"

namespace {

using namespace tpp_test;

/// A packet in hex and the reason it must be dropped for.
struct Row {
  const char* hex;
  std::uint32_t drop;
};

/// Each row's bytes are dropped with the row's reason.
void CheckRows(const Row* rows, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i) {
    EXPECT_EQ(Drop(Hex(rows[i].hex)), rows[i].drop);
  }
}

#define ROWS(...)                         \
  {                                       \
    const Row r[] = {__VA_ARGS__};        \
    CheckRows(r, sizeof r / sizeof r[0]); \
  }

TEST(Drops, BadFormatComesBeforeTheType){ROWS({"40", TPP_LINK_C_BAD_FORMAT}, {"80 00", TPP_LINK_C_BAD_FORMAT}, {"C0", TPP_LINK_C_BAD_FORMAT},
                                              {"50 10 00", TPP_LINK_C_BAD_FORMAT}, {"70", TPP_LINK_C_BAD_FORMAT}, {"FF FF FF", TPP_LINK_C_BAD_FORMAT})}

TEST(Drops, BadType){ROWS({"30", TPP_LINK_C_BAD_TYPE}, {"31 10 00", TPP_LINK_C_BAD_TYPE}, {"3F", TPP_LINK_C_BAD_TYPE})}

TEST(Drops, ReservedFlagComesBeforeTruncated){
    ROWS({"14", TPP_LINK_C_RESERVED_FLAG}, {"18 10", TPP_LINK_C_RESERVED_FLAG}, {"1C 10 00", TPP_LINK_C_RESERVED_FLAG},
         {"1F 10 00 00", TPP_LINK_C_RESERVED_FLAG}, {"22 10 00", TPP_LINK_C_RESERVED_FLAG}, {"24", TPP_LINK_C_RESERVED_FLAG},
         {"28 10 00", TPP_LINK_C_RESERVED_FLAG}, {"2E", TPP_LINK_C_RESERVED_FLAG}, {"2F 10 00 0E", TPP_LINK_C_RESERVED_FLAG})}

TEST(Drops, ReservedFlagInTheStatusOfAProgressAck){
    ROWS({"21 11 00 0E", TPP_LINK_C_RESERVED_FLAG}, {"21 1F 00 0E", TPP_LINK_C_RESERVED_FLAG}, {"21 11 00", TPP_LINK_C_RESERVED_FLAG},
         {"21 11", TPP_LINK_C_TRUNCATED})  // the status is judged once the fixed part is there
}

TEST(Drops,
     TruncatedFixedPart){ROWS({"", TPP_LINK_C_TRUNCATED}, {"10", TPP_LINK_C_TRUNCATED}, {"10 10", TPP_LINK_C_TRUNCATED}, {"11 10", TPP_LINK_C_TRUNCATED},
                              {"20", TPP_LINK_C_TRUNCATED}, {"20 10", TPP_LINK_C_TRUNCATED}, {"21 10", TPP_LINK_C_TRUNCATED}, {"00", TPP_LINK_C_TRUNCATED})}

TEST(Drops, TruncatedInsideAVarint){ROWS({"11 10 00", TPP_LINK_C_TRUNCATED},  // FRAG with no offset byte
                                         {"13 10 00", TPP_LINK_C_TRUNCATED}, {"11 10 00 80", TPP_LINK_C_TRUNCATED},
                                         {"11 10 00 FF 80", TPP_LINK_C_TRUNCATED},  // inside a 3-byte offset
                                         {"11 10 00 00", TPP_LINK_C_TRUNCATED},     // first fragment with no total_len
                                         {"11 10 00 00 80", TPP_LINK_C_TRUNCATED}, {"11 10 00 00 FF 80", TPP_LINK_C_TRUNCATED},
                                         {"21 10 00", TPP_LINK_C_TRUNCATED},  // progress ACK with no offset
                                         {"21 10 00 80", TPP_LINK_C_TRUNCATED}, {"21 10 00 FF 80", TPP_LINK_C_TRUNCATED})}

TEST(Drops, TruncatedHelloAtEveryLengthBelow18) {
  const Bytes hello = Hex("00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00");
  for (std::size_t len = 0; len < hello.size(); ++len) {
    EXPECT_EQ(Drop(Bytes(hello.begin(), hello.begin() + static_cast<std::ptrdiff_t>(len))), TPP_LINK_C_TRUNCATED);
  }
}

TEST(Drops, BadVarintInAnOffset){ROWS({"11 10 00 80 00 AA", TPP_LINK_C_BAD_VARINT},                                                         // not minimal
                                      {"11 10 00 81 80 00 AA", TPP_LINK_C_BAD_VARINT}, {"11 10 00 80 80 80 01 AA", TPP_LINK_C_BAD_VARINT},  // 4 bytes
                                      {"11 10 00 80 80 80", TPP_LINK_C_BAD_VARINT},     // 3 bytes that all continue: too long, whatever follows
                                      {"11 10 00 FF FF 03 AA", TPP_LINK_C_BAD_VARINT},  // 65535
                                      {"11 10 00 FF FF 7F AA", TPP_LINK_C_BAD_VARINT},  // 2097151
                                      {"13 10 00 80 00 AA", TPP_LINK_C_BAD_VARINT})}

TEST(Drops, BadVarintInATotalLen){ROWS({"11 10 00 00 00 20 AA", TPP_LINK_C_BAD_VARINT},           // 0
                                       {"11 10 00 00 81 00 20 AA", TPP_LINK_C_BAD_VARINT},        // not minimal
                                       {"11 10 00 00 80 80 04 20 AA", TPP_LINK_C_BAD_VARINT},     // 65536
                                       {"11 10 00 00 80 80 80 01 20 AA", TPP_LINK_C_BAD_VARINT},  // 4 bytes
                                       {"11 10 00 00 FF FF 7F 20 AA", TPP_LINK_C_BAD_VARINT})}

TEST(Drops, BadVarintInAProgressOffset){ROWS({"21 10 00 00", TPP_LINK_C_BAD_VARINT},  // 0: a progress ACK never has offset 0
                                             {"21 10 00 81 00", TPP_LINK_C_BAD_VARINT}, {"21 10 00 FF FF 03", TPP_LINK_C_BAD_VARINT},
                                             {"21 10 00 80 80 80 01", TPP_LINK_C_BAD_VARINT}, {"21 10 00 80 80 80", TPP_LINK_C_BAD_VARINT})}

TEST(Drops, BadFragmentIsAContinuationWithNoPayloadByte){ROWS({"11 10 05 0E", TPP_LINK_C_BAD_FRAGMENT}, {"13 10 00 0E", TPP_LINK_C_BAD_FRAGMENT},
                                                              {"11 10 00 FE FF 03", TPP_LINK_C_BAD_FRAGMENT}, {"11 10 00 80 01", TPP_LINK_C_BAD_FRAGMENT})}

TEST(Drops, AFirstFragmentWithNoBytesAfterTotalLenIsTheMessageLevelsToJudge){
    ROWS({"13 10 00 00 05", 0}, {"13 00 00 00 05", 0}, {"13 10 00 00 05 20", 0})  // MALFORMED there, not a packet drop
}

TEST(Drops, BadHello){ROWS({"00 00 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // versions 0..0
                           {"00 01 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // lowest 1, highest 0
                           {"00 10 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // lowest 0
                           {"00 12 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // lowest above highest
                           {"00 11 00 00 00 00 00 00 00 00 F4 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // my_nonce 0
                           {"00 11 D4 C3 B2 A1 00 00 00 00 13 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // max_packet 19
                           {"00 11 D4 C3 B2 A1 00 00 00 00 00 00 00 01 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // max_packet 0
                           {"00 11 D4 C3 B2 A1 00 00 00 00 F4 00 00 00 04 01 03 00", TPP_LINK_C_BAD_HELLO},  // max_message 0
                           {"00 11 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 00 01 03 00", TPP_LINK_C_BAD_HELLO},  // frag_window 0
                           {"00 11 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 04 01 E1 2F", TPP_LINK_C_BAD_HELLO},  // names 12257
                           {"01 11 D4 C3 B2 A1 00 00 00 00 F4 00 00 01 04 01 FF FF", TPP_LINK_C_BAD_HELLO})}

TEST(Drops, ValidPacketsHaveNoDropAndTheDropIdsAreTheCounters) {
  ROWS({"10 10 07 20", 0}, {"20 20 00", 0}, {"00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00", 0})
  EXPECT_EQ(TPP_LINK_C_BAD_FORMAT, 8);  // the ids are the positions of spec.md section 3.6
  EXPECT_EQ(TPP_LINK_C_BAD_HELLO, 14);
}

}  // namespace
