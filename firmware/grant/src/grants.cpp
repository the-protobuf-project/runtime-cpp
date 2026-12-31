// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/grant/src/grants.cpp grants.cpp: the kept grant of the device, its
 * start, its replacement and its removal (grants.hpp). @ingroup fw_grant */
#include "tpp/firmware/grant/grants.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace tpp::fw {

link::Result<Grants> Grants::make(Store& store, WriteBudget& budget,
                                  const GrantSelf& self) {
  if (self.verify == nullptr) {
    return link::Status::InvalidArgument;
  }
  return Grants(store, budget, self);
}

void Grants::start() {
  if (store_ == nullptr) {
    return;
  }
  std::array<std::byte, kGrantSize> stored{};
  const Loaded loaded = store_->load(kKeyGrant, stored);
  if (!loaded.ok() || loaded.size != kGrantSize) {
    return;
  }
  if (CheckGrant(stored, self_, {}).answer != link::Rpc::Ok) {
    return;  // grants nothing; the bytes stay in the store as they are
  }
  kept_ = stored;
  features_ = DecodeGrant(kept_).features;
  held_ = true;
}

bool Grants::take_write() {
  return budget_->take(1);
}

GrantVerdict Grants::create(std::span<const std::byte> grant) {
  if (store_ == nullptr) {
    return GrantVerdict{
        .answer = link::Rpc::Unavailable, .reason = "store", .same = false};
  }
  const std::span<const std::byte> kept =
      held_ ? std::span<const std::byte>(kept_) : std::span<const std::byte>();
  const GrantVerdict verdict = CheckGrant(grant, self_, kept);
  if (verdict.answer != link::Rpc::Ok || verdict.same) {
    return verdict;
  }
  if (!take_write()) {
    return GrantVerdict{
        .answer = link::Rpc::ResourceExhausted, .reason = "too often", .same = false};
  }
  if (!store_->save(kKeyGrant, grant).ok()) {
    budget_->give_back();
    return GrantVerdict{
        .answer = link::Rpc::Unavailable, .reason = "store", .same = false};
  }
  std::copy(grant.begin(), grant.end(), kept_.begin());
  features_ = DecodeGrant(kept_).features;
  held_ = true;
  return verdict;
}

GrantVerdict Grants::remove() {
  if (store_ == nullptr || (!held_ && !store_->holds(kKeyGrant))) {
    return GrantVerdict{};
  }
  if (!take_write()) {
    return GrantVerdict{
        .answer = link::Rpc::ResourceExhausted, .reason = "too often", .same = false};
  }
  if (!store_->erase(kKeyGrant).ok()) {
    budget_->give_back();
    return GrantVerdict{
        .answer = link::Rpc::Unavailable, .reason = "store", .same = false};
  }
  kept_ = {};
  features_ = 0;
  held_ = false;
  return GrantVerdict{};
}

}  // namespace tpp::fw
