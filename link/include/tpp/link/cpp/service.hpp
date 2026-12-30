// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/cpp/service.hpp
 * What a generated service is made of (generator.md 12.6): Binding, the borrowed link and
 * the result of Use, which every port is made from, and Bind, the check that Use does on
 * the link of a service: the table, then the handler entries. The generated header holds
 * a Binding and calls Bind; it holds no protocol logic.
 * @ingroup link_cpp */
#ifndef TPP_LINK_CPP_SERVICE_HPP_
#define TPP_LINK_CPP_SERVICE_HPP_

#include <array>
#include <chrono>
#include <concepts>
#include <span>

#include "tpp/link/cpp/base.hpp"

namespace tpp::link {

/**
 * The link a service borrowed and how Use went: a word for the link and a word for the
 * status. The link is null when the status is not Ok. Every operation of a port answers
 * the status when it is not Ok, so a service whose Use failed (another table, no room in
 * the handler table, a second Use) does nothing and says why.
 */
struct Binding {
  LinkBase* link = nullptr;  ///< The borrowed link; null when Use failed.
  Status status{};           ///< Ok, or why Use failed.
};

/** A handle that gives its link with operator->, such as Connection. A Link<L> is not
 * one: it goes to the overload that takes a LinkBase&. */
template <class H>
concept LinkHandle = requires(const H& h) {
  { h.operator->() } -> std::convertible_to<LinkBase*>;
};

/** The deadline of a call in milliseconds for the C core: a negative one is 0, and one
 * above 32 bits is cut to it. @param d the deadline @return the deadline of a call in
 * milliseconds for the C core */
constexpr std::uint32_t deadline_ms(std::chrono::milliseconds d) {
  return d.count() < 0              ? 0u
         : d.count() > 0xFFFFFFFFLL ? 0xFFFFFFFFu
                                    : static_cast<std::uint32_t>(d.count());
}

/**
 * Use of a service on link: checks that the link was made with this table (names.count,
 names.digest and schema_digest, the numbers of the table unit), then
 * LinkBase::reserve takes one handler entry for each id of handled (the topics it
 subscribes and the methods it serves) and retires each id of retired (the ids of the
 * table unit that were removed). BadState for a null link (a closed Connection), the
 status of the link when it was not initialised, InvalidArgument for another table,
 * and the result of reserve: BufferTooSmall for a handler table too small,
 InvalidArgument when another Use of a service of these ids came first.
 @param link the link @param names the name table of the service @param schema_digest the
 schema digest of the service @param handled the method numbers this side serves
 @param retired the method numbers retired from the service @return the binding */
inline Binding Bind(LinkBase* link, const Names& names, std::uint32_t schema_digest,
                    std::span<const std::uint32_t> handled,
                    std::span<const std::uint32_t> retired) {
  if (link == nullptr) {
    return {nullptr, Status::BadState};
  }
  if (!link->ok()) {
    return {nullptr, link->status()};
  }
  if (link->names_count() != names.count || link->names_digest() != names.digest ||
      link->schema_digest() != schema_digest) {
    return {nullptr, Status::InvalidArgument};
  }
  const Status s = link->reserve(handled, retired);
  return {s.ok() ? link : nullptr, s};
}

/** Bind for the arrays of a generated header: one function for every service, so a
 * service adds a call and its two arrays, not a copy of the check. @param link the link
 * @param names the name table of the service @param schema_digest the schema digest of
 * the service @param handled the method numbers this side serves @param retired the
 * method numbers retired from the service @return the binding */
template <std::size_t Handled, std::size_t Retired>
Binding Bind(LinkBase* link, const Names& names, std::uint32_t schema_digest,
             const std::array<std::uint32_t, Handled>& handled,
             const std::array<std::uint32_t, Retired>& retired) {
  return Bind(link, names, schema_digest, std::span<const std::uint32_t>(handled),
              std::span<const std::uint32_t>(retired));
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_SERVICE_HPP_
