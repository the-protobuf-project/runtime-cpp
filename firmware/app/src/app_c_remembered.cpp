// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/src/app_c_remembered.cpp app_c_remembered.cpp:
 * tpp/firmware/settings/remembered.h over tpp::fw::Remembered. Each function checks its
 * pointers and the size; no behaviour is added here. @ingroup fw_app */
#include <array>
#include <cstddef>
#include <cstring>

#include "tpp/firmware/app/app_c.hpp"

namespace {
/// True when the handle was filled. @param f the handle @return true when it has its
/// functions and its field
bool Good(const tpp_fw_remembered* f) {
  return f != nullptr && f->ops != nullptr && f->field != nullptr;
}
}  // namespace

bool tpp_fw_remembered_get(const tpp_fw_remembered* field, void* value, uint32_t size) {
  return Good(field) && value != nullptr && size == field->ops->size &&
         field->ops->get(field->field, value);
}

int32_t tpp_fw_remembered_keep(const tpp_fw_remembered* field, const void* value,
                               uint32_t size) {
  if (!Good(field) || value == nullptr || size != field->ops->size) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  field->ops->keep(field->field, value);
  return TPP_LINK_OK;
}

int32_t tpp_fw_remembered_keep_text(const tpp_fw_remembered* field, const char* text) {
  if (!Good(field) || !field->ops->text || text == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  std::array<char, tpp::fw::Store::kMaxValue> room{};  // as large as any field
  const void* end = std::memchr(text, 0, field->ops->size);
  if (end == nullptr) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  std::memcpy(room.data(), text,
              static_cast<std::size_t>(static_cast<const char*>(end) - text));
  field->ops->keep(field->field, room.data());
  return TPP_LINK_OK;
}

int32_t tpp_fw_remembered_forget(const tpp_fw_remembered* field) {
  if (!Good(field)) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  field->ops->forget(field->field);
  return TPP_LINK_OK;
}
