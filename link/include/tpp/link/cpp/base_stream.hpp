/**
 * @file base_stream.hpp
 * The members of LinkBase that are about streaming calls and are not templates: the four sends of the C core (spec.md section 7.7) with the time kept.
 */
#ifndef TPP_LINK_CPP_BASE_STREAM_HPP_
#define TPP_LINK_CPP_BASE_STREAM_HPP_

#include "tpp/link/cpp/base_dispatch.hpp"

namespace tpp::link {

/** The definition of LinkBase::send_item (documented in base.hpp). */
inline Status LinkBase::send_item(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_send_item(c_, call_id, payload.empty() ? nullptr : reinterpret_cast<const std::uint8_t*>(payload.data()),
                                           static_cast<std::uint32_t>(payload.size()), now));
}

/** The definition of LinkBase::end (documented in base.hpp). */
inline Status LinkBase::end(std::uint32_t call_id, std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_end(c_, call_id, now));
}

/** The definition of LinkBase::send_ritem (documented in base.hpp). */
inline Status LinkBase::send_ritem(std::uint32_t call_id, std::span<const std::byte> payload, std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_send_ritem(c_, call_id, payload.empty() ? nullptr : reinterpret_cast<const std::uint8_t*>(payload.data()),
                                            static_cast<std::uint32_t>(payload.size()), now));
}

/** The definition of LinkBase::consume (documented in base.hpp). */
inline Status LinkBase::consume(Side side, std::uint32_t call_id, std::uint32_t n, std::uint64_t now) {
  now_ = now;
  return Status::from_c(tpp_link_consume(c_, static_cast<std::uint32_t>(side), call_id, n, now));
}

}  // namespace tpp::link

#endif  // TPP_LINK_CPP_BASE_STREAM_HPP_
