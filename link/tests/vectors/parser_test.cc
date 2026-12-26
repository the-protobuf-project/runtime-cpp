// Tests of the linkvec parser: the grammar of vectors.md, errors named by file and line, and every real vector file.
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "gtest/gtest.h"
#include "parser.h"

namespace linkvec {
namespace {

// Parses text as the file "t.linkvec"; false with the error in *e.
bool Parse(const std::string& text, File* f, ParseError* e) {
  return ParseText(text, "t.linkvec", f, e);
}

// The error of text, or "NO ERROR".
std::string ErrorOf(const std::string& text) {
  File f;
  ParseError e;
  return Parse(text, &f, &e) ? "NO ERROR" : e.Format();
}

bool Has(const std::string& s, const std::string& part) {
  const bool found = s.find(part) != std::string::npos;
  if (!found) {
    std::fprintf(stderr, "'%s' not found in: %s\n", part.c_str(), s.c_str());
  }
  return found;
}

TEST(Parser, ReadsCasesMacrosAndDefaults) {
  File f;
  ParseError e;
  ASSERT_TRUE(Parse("linkvec 1\n# comment\nmacro hello\n  up 11223344   # trailing\n  tx 00FF\nend\n\n"
                    "case first\n  ref 4.1 the text\n  link mtu=24 integrity=0\n  link names=1 digests=00000000,0000002A codecs=1,3\n"
                    "  ignore event CAN_SEND\n  run hello\n  now 5\n  got event OPEN arg=3\n  count CRC=1 GAP=0\nend\n", &f, &e));
  ASSERT_EQ(f.cases.size(), 1u);
  const Case& c = f.cases[0];
  EXPECT_EQ(c.name, "first");
  EXPECT_EQ(c.ref, "4.1 the text");
  EXPECT_EQ(c.link.mtu, 24u);
  EXPECT_FALSE(c.link.integrity);
  EXPECT_TRUE(c.link.ordered);
  EXPECT_EQ(c.link.max_packet, 244u);
  EXPECT_EQ(c.link.setup_timeout, 10000u);
  EXPECT_EQ(c.link.digests.size(), 2u);
  EXPECT_EQ(c.link.codecs.size(), 2u);
  EXPECT_EQ(c.ignored.size(), 1u);
  ASSERT_EQ(c.steps.size(), 5u);
  EXPECT_EQ(c.steps[0].op, Op::kUp);
  EXPECT_EQ(c.steps[0].macro, "hello");
  EXPECT_EQ(c.steps[0].line, 4);
  EXPECT_EQ(c.steps[0].run_line, 13);
  EXPECT_EQ(c.steps[1].text, "tx 00FF");
  EXPECT_EQ(c.steps[2].macro, "");
  EXPECT_EQ(c.steps[4].args.size(), 2u);
}

TEST(Parser, ClockIsAStepWithAMillisecondValue) {
  File f;
  ParseError e;
  ASSERT_TRUE(Parse("linkvec 1\ncase c\n  clock 5\n  set_mtu 30\n  clock 18446744073709551615\nend\n", &f, &e));
  ASSERT_EQ(f.cases[0].steps.size(), 3u);
  EXPECT_EQ(f.cases[0].steps[0].op, Op::kClock);
  EXPECT_EQ(f.cases[0].steps[0].pos, "5");
  EXPECT_EQ(f.cases[0].steps[2].pos, "18446744073709551615");  // a u64
  const std::string h = "linkvec 1\n";
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  clock\nend\n"), "t.linkvec:3: missing or unexpected"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  clock x\nend\n"), "t.linkvec:3: expected a decimal number"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  clock 5 6\nend\n"), "t.linkvec:3: unexpected token '6'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  clock 5 -> OK\nend\n"), "t.linkvec:3:"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  clock 1\n  link mtu=30\nend\n"), "t.linkvec:4: link: only before the first step"));
}

TEST(Parser, MacroMayComeAfterTheCase) {
  File f;
  ParseError e;
  EXPECT_TRUE(Parse("linkvec 1\ncase a\n  run m\nend\nmacro m\n  down\nend\n", &f, &e));
}

TEST(Parser, FunctionCases) {
  File f;
  ParseError e;
  ASSERT_TRUE(Parse("linkvec 1\ncase a\n  crc prefix=- packet=00 -> 0000000F\nend\ncase b\n  cobs_decode 00 -> ERROR\nend\n", &f, &e));
  EXPECT_TRUE(f.cases[0].function);
  EXPECT_TRUE(f.cases[1].function);
  EXPECT_EQ(f.cases[1].steps[0].result, "ERROR");
}

TEST(Parser, ErrorsNameFileAndLine) {
  const std::string h = "linkvec 1\n";
  EXPECT_TRUE(Has(ErrorOf(""), "t.linkvec:1:"));
  EXPECT_TRUE(Has(ErrorOf("linkvec 2\n"), "t.linkvec:1: the first line must be"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  jump 1\nend\n"), "t.linkvec:3: unknown step 'jump'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  rx 0\nend\n"), "t.linkvec:3: expected bytes"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  rx abcd\nend\n"), "t.linkvec:3:"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  publish ch=1 id=33 ack=0 payload=01 -> MAYBE\nend\n"), "t.linkvec:3: unknown RESULT 'MAYBE'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  publish ch=1 id=33 payload=01 -> OK\nend\n"), "t.linkvec:3: missing key 'ack'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  count NOPE=1\nend\n"), "t.linkvec:3: count: unknown counter"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  got event NOPE\nend\n"), "t.linkvec:3: unknown event"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  got event CAN_SEND arg=1\nend\n"), "t.linkvec:3:"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  state OPENISH\nend\n"), "t.linkvec:3: unknown state"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  now 1\n  link mtu=30\nend\n"), "t.linkvec:4: link: only before the first step"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  link speed=3\nend\n"), "t.linkvec:3: unknown link key 'speed'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  link names=2 digests=00000000\nend\n"), "digests has 1 values, names=2 needs 3"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  run nothing\nend\n"), "t.linkvec:3: run: no macro named 'nothing'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\nend\ncase a\nend\n"), "t.linkvec:4: name 'a' already used at line 2"));
  EXPECT_TRUE(Has(ErrorOf(h + "case Bad\nend\n"), "t.linkvec:2: name 'Bad'"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  up 11223344\n"), "t.linkvec:2: missing 'end'"));
  EXPECT_TRUE(Has(ErrorOf(h + "macro m\n  run m\nend\n"), "t.linkvec:3: a macro holds only steps"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  crc prefix=- packet=00 -> 0000000F\n  down\nend\n"), "a function case has exactly one step"));
  EXPECT_TRUE(Has(ErrorOf(h + "case a\n  call ch=1 id=33 deadline=5 payload=- -> OK\nend\n"), "t.linkvec:3: call:"));
}

// MALFORMED is the result of a handler only (vectors.md section 2): on_message, on_request and its reply form.
TEST(Parser, MalformedIsAHandlerResultOnly) {
  const std::string h = "linkvec 1\ncase a\n  ";
  EXPECT_EQ(ErrorOf(h + "on_message -> MALFORMED\n  on_request -> MALFORMED\n  on_request reply status=0 payload=- -> MALFORMED\nend\n"),
            "NO ERROR");
  EXPECT_EQ(ErrorOf(h + "on_message -> MALFORMED\n  on_message -> INVALID_ARGUMENT\nend\n"), "NO ERROR");
  const char* const others[] = {"publish ch=1 id=33 ack=0 payload=01", "call ch=1 id=33 deadline=5 payload=01", "cancel call=1",
                                "reply call=1 status=0 payload=-", "ping", "close reason=0"};
  for (const char* step : others) {
    EXPECT_TRUE(Has(ErrorOf(h + step + " -> MALFORMED\nend\n"), "t.linkvec:3: unknown RESULT 'MALFORMED'"));
  }
  EXPECT_TRUE(Has(ErrorOf(h + "on_message -> MAYBE\nend\n"), "t.linkvec:3: unknown RESULT 'MAYBE'"));
}

// Events without an argument (vectors.md section 2): CAN_SEND, NAMES_DIFFER, SCHEMAS_DIFFER, INCOMPATIBLE_VERSION, NO_COMMON_CODEC.
TEST(Parser, EventsWithoutArgumentRefuseOne) {
  const char* const names[] = {"CAN_SEND", "NAMES_DIFFER", "SCHEMAS_DIFFER", "INCOMPATIBLE_VERSION", "NO_COMMON_CODEC"};
  for (const char* name : names) {
    const std::string step = std::string("linkvec 1\ncase a\n  got event ") + name;
    EXPECT_EQ(ErrorOf(step + "\nend\n"), "NO ERROR");
    EXPECT_TRUE(Has(ErrorOf(step + " arg=0\nend\n"), "t.linkvec:3: event " + std::string(name) + ": bad or unexpected arg"));
    EXPECT_TRUE(Has(ErrorOf(step + " arg=SEND\nend\n"), "bad or unexpected arg 'SEND'"));
  }
  const std::string h = "linkvec 1\ncase a\n  got event ";
  EXPECT_EQ(ErrorOf(h + "SESSION_LOST arg=SETUP_TIMEOUT\nend\n"), "NO ERROR");
  EXPECT_EQ(ErrorOf(h + "SESSION_LOST arg=MTU\nend\n"), "NO ERROR");
  EXPECT_TRUE(Has(ErrorOf(h + "SESSION_LOST arg=LOCAL_CLOSE\nend\n"), "bad or unexpected arg 'LOCAL_CLOSE'"));
  EXPECT_EQ(ErrorOf(h + "ESTABLISHED_NOT_OPEN arg=MALFORMED\nend\n"), "NO ERROR");
  EXPECT_EQ(ErrorOf(h + "CALL_EXPIRED arg=3\nend\n"), "NO ERROR");
}

// The files of the vectors: LINKVEC_FILES (paths) and LINKVEC_LISTED (the names the BUILD files run), separated by spaces.
std::vector<std::string> Words(const char* name) {
  std::vector<std::string> out;
  const char* value = std::getenv(name);
  std::istringstream in(value != nullptr ? value : "");
  std::string w;
  while (in >> w) {
    out.push_back(w);
  }
  return out;
}

TEST(Parser, EveryVectorFileParsesWithoutError) {
  const std::vector<std::string> files = Words("LINKVEC_FILES");
  ASSERT_TRUE(!files.empty());
  for (const std::string& path : files) {
    File f;
    ParseError e;
    const bool ok = ParseFile(path, &f, &e);
    if (!ok) {
      std::fprintf(stderr, "%s\n", e.Format().c_str());
    }
    EXPECT_TRUE(ok);
    EXPECT_FALSE(f.cases.empty());
  }
}

TEST(Parser, EveryVectorFileIsListedForARun) {
  const std::vector<std::string> files = Words("LINKVEC_FILES");
  const std::vector<std::string> listed = Words("LINKVEC_LISTED");
  EXPECT_EQ(files.size(), listed.size());
  for (const std::string& path : files) {
    const std::size_t slash = path.rfind('/');
    const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
    bool found = false;
    for (const std::string& name : listed) {
      found = found || name == base;
    }
    if (!found) {
      std::fprintf(stderr, "%s is not in link/tests/vectors/vectors.bzl (VECTOR_FILES)\n", base.c_str());
    }
    EXPECT_TRUE(found);
  }
}

}  // namespace
}  // namespace linkvec
