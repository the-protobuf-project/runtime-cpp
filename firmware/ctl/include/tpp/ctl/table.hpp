// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file firmware/ctl/include/tpp/ctl/table.hpp table.hpp: what a generated command-line client knows of its service: the names of the methods, fields and enum values. nanopb's own descriptors say where a field is in
 * memory and how large it is, so nothing of that is here. The rows are written by protoc-gen-firmware (gen/host/NAME.ctl.cpp) and never by hand. @ingroup fw_ctl */
#ifndef TPP_CTL_TABLE_HPP_
#define TPP_CTL_TABLE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

#include <pb.h>

#include "tpp/link.hpp"

namespace tpp::ctl {

struct MessageRow;  ///< One message, below.
class Flight;       ///< One call on its way (flight.hpp).

/// How a value is read and written. The width of a number is in nanopb's descriptor.
enum class Type : std::uint8_t {
  Flag,      ///< A bool: true or false.
  Signed,    ///< A whole number with a sign.
  Unsigned,  ///< A whole number without one.
  Real,      ///< A float or a double.
  Enum,      ///< An enum: the name of a value, or its number.
  Text,      ///< A string.
  Bytes,     ///< Bytes, as hex digits.
  Message,   ///< A message with fields of its own.
};

/// One value of an enum.
struct EnumRow {
  const char* name;     ///< Its name in the proto.
  std::int32_t number;  ///< Its number.
};

/// One field of a message.
struct FieldRow {
  std::uint32_t number;                  ///< The field number.
  const char* name;                      ///< The name in the proto.
  Type type;                             ///< What it holds.
  const char* help;                      ///< The first sentence of its comment, or "".
  std::span<const EnumRow> values = {};  ///< Type::Enum: the values.
  const MessageRow* message = nullptr;   ///< Type::Message: what is in it.
  const char* fill = nullptr;            ///< The text that a request has here when nobody gives one: the name of a singleton. Null: none.
};

/// One message.
struct MessageRow {
  const pb_msgdesc_t* fields;      ///< nanopb's descriptor.
  std::size_t size;                ///< The size of the struct in bytes.
  std::span<const FieldRow> rows;  ///< The fields.
};

/// What travels in each direction.
enum class Kind : std::uint8_t {
  Unary,          ///< One request, one reply.
  ReplyStream,    ///< One request, a stream of replies.
  RequestStream,  ///< A stream of requests, one reply.
  BothStreams,    ///< A stream in both directions.
};

/// One method: a command of the program.
struct MethodRow {
  const char* command;                                         ///< The word of the command line: SwitchLed is switch-led.
  const char* name;                                            ///< The name in the proto.
  Kind kind;                                                   ///< What travels.
  const char* help;                                            ///< The first sentence of its comment, or "".
  const MessageRow& request;                                   ///< The request, or one item of its stream.
  const MessageRow& reply;                                     ///< The reply, or one item of its stream.
  link::Status (*start)(const void* service, Flight& flight);  ///< Starts the call on the generated service.
};

/// The whole program.
struct Program {
  const char* name;                    ///< The name of the program.
  const char* help;                    ///< The first sentence of the comment of the service, or "".
  std::span<const MethodRow> methods;  ///< The commands.
};

}  // namespace tpp::ctl

#endif  // TPP_CTL_TABLE_HPP_
