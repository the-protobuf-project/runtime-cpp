// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/tests/grant_test.cpp grant_test.cpp: the fields of a grant, and
 * each row of the table "What is refused" of docs/grants.md, in its order.
 * @ingroup fw_grant */
#include <gtest/gtest.h>

#include <cstdint>
#include <span>

#include "grant_rig.hpp"

using grant_test::Bytes;
using grant_test::Make;
using grant_test::Put;
using grant_test::Resign;
using grant_test::Self;
using tpp::fw::CheckGrant;
using tpp::fw::GrantVerdict;
using tpp::link::Rpc;

namespace {

/// Checks b against no kept grant. @param b the grant @return the verdict
GrantVerdict Check(const Bytes& b) {
  return CheckGrant(b, Self(), {});
}

/// Expects a refusal with its answer and reason. @param v the verdict @param rpc the
/// answer @param reason the reason
void Refused(const GrantVerdict& v, Rpc rpc, const char* reason) {
  EXPECT_EQ(v.answer, rpc);
  EXPECT_STREQ(v.reason, reason);
}

TEST(Grant, TheFieldsAreReadLittleEndian) {
  const Bytes b = Make(9, 0x8000000000000005u);
  const auto f = tpp::fw::DecodeGrant(b);
  EXPECT_EQ(f.version, 1u);
  EXPECT_EQ(f.sig_alg, tpp::fw::kGrantEd25519);
  EXPECT_EQ(f.key_id, grant_test::kKey);
  EXPECT_EQ(f.device_id, tpp::fw::sim::kTestDeviceId);
  EXPECT_EQ(f.product_id, grant_test::kProduct);
  EXPECT_EQ(f.serial, 9u);
  EXPECT_EQ(f.features, 0x8000000000000005u);
}

TEST(Grant, AGoodGrantPasses) {
  int calls = 0;
  const GrantVerdict v = CheckGrant(Make(1, 3), Self(&calls), {});
  EXPECT_EQ(v.answer, Rpc::Ok);
  EXPECT_STREQ(v.reason, "");
  EXPECT_FALSE(v.same);
  EXPECT_EQ(calls, 1);
}

TEST(Grant, EachRowIsRefusedWithItsReason) {
  const Bytes good = Make(1, 3);
  Refused(CheckGrant(std::span(good).first(127), Self(), {}), Rpc::InvalidArgument,
          "grant size");
  Bytes b = good;
  Put(b, 0, 1, 2);
  Refused(Check(b), Rpc::FailedPrecondition, "grant version");
  b = good;
  Put(b, 2, 2, 1);
  Refused(Check(b), Rpc::FailedPrecondition, "grant needs a clock");
  b = good;
  Put(b, 52, 8, 1);
  Refused(Check(b), Rpc::FailedPrecondition, "grant needs a clock");
  b = good;
  Put(b, 60, 4, 1);
  Refused(Check(b), Rpc::FailedPrecondition, "grant reserved");
  b = good;
  Put(b, 1, 1, 2);  // ECDSA P-256: not in this firmware
  Refused(Check(b), Rpc::FailedPrecondition, "grant algorithm");
  b = good;
  Put(b, 4, 4, 8);
  Resign(b);
  Refused(Check(b), Rpc::PermissionDenied, "grant key");
  b = good;
  b[100] ^= std::byte{1};
  Refused(Check(b), Rpc::PermissionDenied, "grant signature");
  b = good;
  Put(b, 44, 8, 0xff);  // the body changed, the signature did not
  Refused(Check(b), Rpc::PermissionDenied, "grant signature");
  b = good;
  b[8] ^= std::byte{1};
  Resign(b);
  Refused(Check(b), Rpc::PermissionDenied, "grant device");
  b = good;
  b[24] ^= std::byte{1};
  Resign(b);
  Refused(Check(b), Rpc::PermissionDenied, "grant device");
}

TEST(Grant, AnotherDevicesGrantIsNamedOnlyAfterItsSignatureVerified) {
  Bytes b = Make(1, 3);
  b[8] ^= std::byte{1};  // another device, and the signature no longer fits either
  Refused(Check(b), Rpc::PermissionDenied, "grant signature");
}

TEST(Grant, NoSignatureCheckIsNoAlgorithm) {
  tpp::fw::GrantSelf none = Self();
  none.verify = nullptr;
  Refused(CheckGrant(Make(1, 3), none, {}), Rpc::FailedPrecondition, "grant algorithm");
}

TEST(Grant, TheSerialIsComparedWithTheKeptGrant) {
  const Bytes kept = Make(5, 3);
  Refused(CheckGrant(Make(4, 3), Self(), kept), Rpc::FailedPrecondition, "grant older");
  Refused(CheckGrant(Make(5, 1), Self(), kept), Rpc::FailedPrecondition, "grant serial");
  const GrantVerdict same = CheckGrant(kept, Self(), kept);
  EXPECT_EQ(same.answer, Rpc::Ok);
  EXPECT_TRUE(same.same);
  const GrantVerdict later = CheckGrant(Make(6, 0), Self(), kept);
  EXPECT_EQ(later.answer, Rpc::Ok);  // a later grant may take features back
  EXPECT_FALSE(later.same);
}

}  // namespace
