// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/help.cpp help.cpp: the help texts, from the table.
 * @ingroup fw_ctl */
#include <algorithm>

#include <pb_common.h>

#include "tpp/ctl/message.hpp"
#include "words.hpp"

namespace tpp::ctl {
namespace {

/// What a value of the field looks like. @param f the field @return its shape for the
/// help, e.g. NUMBER, or the names of an enum between bars
std::string Shape(const FieldRow& f) {
  switch (f.type) {
    case Type::Flag:
      return "true|false";
    case Type::Signed:
    case Type::Unsigned:
      return "NUMBER";
    case Type::Real:
      return "DECIMAL";
    case Type::Text:
      return "TEXT";
    case Type::Bytes:
      return "HEX";
    case Type::Message:
      return "{}";
    case Type::Enum:
      break;
  }
  std::string all;
  for (const EnumRow& v : f.values) {
    all += (all.empty() ? "" : "|") + std::string(v.name);
  }
  return all;
}

/// True when nanopb keeps a list for the field. @param row the message @param f the field
/// @return true for a repeated field
bool IsList(const MessageRow& row, const FieldRow& f) {
  Memory empty(row);
  pb_field_iter_t field;
  return pb_field_iter_begin(&field, row.fields, empty.data()) &&
         pb_field_iter_find(&field, f.number) &&
         PB_HTYPE(field.type) == PB_HTYPE_REPEATED;
}

/// Prints the fields of a message; before stands in front of each name. @param to where
/// they are printed @param row the message @param before what stands in front of each
/// name
void PrintFields(std::FILE* to, const MessageRow& row, const std::string& before) {
  for (const FieldRow& f : row.rows) {
    const bool list = IsList(row, f);
    const std::string name = before + f.name;
    if (f.type == Type::Message && !f.message->rows.empty()) {
      PrintFields(to, *f.message, name + (list ? ".0." : "."));
      continue;
    }
    std::string text = f.help;
    if (list) {
      text +=
          text.empty() ? "May be given more than once." : " May be given more than once.";
    }
    if (f.fill != nullptr) {
      text +=
          (text.empty() ? "\"" : " \"") + std::string(f.fill) + "\" when it is left out.";
    }
    std::fprintf(to, "  --%s %s%s%s\n", name.c_str(), Shape(f).c_str(),
                 text.empty() ? "" : "\n        ", text.c_str());
  }
}
}  // namespace

void PrintUsage(std::FILE* to, const Program& program) {
  std::fprintf(to,
               "usage: %s [--timeout SECONDS] [--stay SECONDS] [--key-file PATH "
               "[--key-id N]] PORT COMMAND [--field value ...]\n       %s help COMMAND\n",
               program.name, program.name);
  if (*program.help != 0) {
    std::fprintf(to, "%s\n", program.help);
  }
  std::size_t width = 0;
  for (const MethodRow& m : program.methods) {
    width = std::max(width, std::string(m.command).size());
  }
  std::fputs("\ncommands:\n", to);
  for (const MethodRow& m : program.methods) {
    std::fprintf(to, "  %-*s  %s\n", static_cast<int>(width), m.command, m.help);
  }
  std::fputs(
      "\nPORT is the serial port of the device. The answer is one line of JSON; a stream "
      "gives one line for each item.\n"
      "--timeout  how long the call may take\n"
      "--stay     how long to stay connected after the answer, 0 when not given; for a "
      "stream of answers: stop it after this time\n"
      "--key-file for a device with encryption: the file that \"fw key new\" wrote; "
      "--key-id is the number of the key, 1 when not given\n",
      to);
}

void PrintCommand(std::FILE* to, const Program& program, const MethodRow& method) {
  std::fprintf(to, "usage: %s PORT %s [--field value ...]\n%s\n", program.name,
               method.command, method.help);
  if (method.request.rows.empty()) {
    std::fputs("It has no fields.\n", to);
  }
  PrintFields(to, method.request, "");
  if (method.kind == Kind::RequestStream || method.kind == Kind::BothStreams) {
    std::fputs(
        "It sends a stream: with fields on the command line that is the one item, else "
        "each line of standard input is an item, written as --field value ...\n",
        to);
  }
}

}  // namespace tpp::ctl
