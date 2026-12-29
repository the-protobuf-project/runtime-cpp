/** @file link/adapters/nanopb/tests/c_test.c The C side of the adapter: tpp_link_codec over nanopb, with the messages of adapter_test.proto and of the starter. Exit 0 when every check holds. @ingroup link_nanopb */
#include <stdio.h>
#include <string.h>

#include "acme/thermo/v1/thermo.pb.h"
#include "adapter_test.pb.h"
#include "tpp/link/nanopb.h"
#include "vectors.h"

TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Sample, SAMPLE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Nothing, NOTHING_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ConfigureReportingRequest, CONFIGURE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ReplayReadingsRequest, REPLAY_REQUEST_MAX_SIZE);
/* A bound that a message of the proto cannot reach: the encoder must stop at it, not at the buffer. */
TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Inner, 3u);

/* The codecs, as the generated codecs struct holds them. */
static const tpp_link_codec k_sample = TPP_LINK_NANOPB_CODEC(tpp_adapter_test_Sample, SAMPLE_MAX_SIZE);
static const tpp_link_codec k_nothing = TPP_LINK_NANOPB_CODEC(tpp_adapter_test_Nothing, NOTHING_MAX_SIZE);
static const tpp_link_codec k_replay = TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ReplayReadingsRequest, REPLAY_REQUEST_MAX_SIZE);
static const tpp_link_codec k_publish = TPP_LINK_NANOPB_CODEC(acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);
static const tpp_link_codec k_configure = TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ConfigureReportingRequest, CONFIGURE_MAX_SIZE);
static const tpp_link_codec k_inner_small = TPP_LINK_NANOPB_CODEC(tpp_adapter_test_Inner, 3u);

static int failures;
#define CHECK(cond) do { if (!(cond)) { printf("FAILED line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

/** A Sample with every field set, the one of tests/vector.txtpb. */
static tpp_adapter_test_Sample vector_sample(void) {
    tpp_adapter_test_Sample m = tpp_adapter_test_Sample_init_zero;
    m.id = 300; m.stamp = -2; m.offset = -3; m.ratio = 1.5f;
    strcpy(m.name, "thermo");
    m.data.size = 3; m.data.bytes[0] = 1; m.data.bytes[1] = 2; m.data.bytes[2] = 0xff;
    m.values_count = 4; m.values[0] = 1; m.values[1] = 2; m.values[2] = 3; m.values[3] = -1;
    m.has_inner = true; m.inner.delta = -7; m.inner.on = true;
    m.items_count = 2; m.items[0].delta = 1; m.items[1].on = true;
    m.mode = tpp_adapter_test_Mode_MODE_SLOW;
    return m;
}

/** The hex of bytes. */
static void to_hex(const uint8_t *b, uint32_t n, char *out) {
    static const char digits[] = "0123456789abcdef";
    for (uint32_t i = 0; i < n; i++) {
        out[(size_t)2 * i] = digits[b[i] >> 4];
        out[2 * i + 1] = digits[b[i] & 15u];
    }
    out[(size_t)2 * n] = 0;
}

/** Two Samples are equal field by field. */
static int same_sample(const tpp_adapter_test_Sample *a, const tpp_adapter_test_Sample *b) {
    return a->id == b->id && a->stamp == b->stamp && a->offset == b->offset && a->ratio == b->ratio && strcmp(a->name, b->name) == 0 &&
           a->data.size == b->data.size && memcmp(a->data.bytes, b->data.bytes, a->data.size) == 0 && a->values_count == b->values_count &&
           memcmp(a->values, b->values, a->values_count * sizeof a->values[0]) == 0 && a->has_inner == b->has_inner && a->inner.delta == b->inner.delta &&
           a->inner.on == b->inner.on && a->items_count == b->items_count && a->items[0].delta == b->items[0].delta && a->items[1].on == b->items[1].on &&
           a->mode == b->mode;
}

/** A round trip through the adapter and through nanopb alone: the bytes are equal, and equal to what protoc writes. */
static void test_round_trip(void) {
    tpp_adapter_test_Sample m = vector_sample(), back, alone;
    uint8_t a[SAMPLE_MAX_SIZE], b[SAMPLE_MAX_SIZE];
    char hex[2 * SAMPLE_MAX_SIZE + 1];
    uint32_t n = 0;
    pb_ostream_t os = pb_ostream_from_buffer(b, sizeof b);
    CHECK(k_sample.encode(&m, a, sizeof a, &n) == TPP_LINK_OK);
    CHECK(pb_encode(&os, tpp_adapter_test_Sample_fields, &m) && os.bytes_written == n && memcmp(a, b, n) == 0);
    to_hex(a, n, hex);
    CHECK(strcmp(hex, VECTOR_HEX) == 0);
    CHECK(k_sample.decode(a, n, &back) == TPP_LINK_OK && same_sample(&m, &back));
    {
        pb_istream_t is = pb_istream_from_buffer(b, n);
        CHECK(pb_decode(&is, tpp_adapter_test_Sample_fields, &alone) && same_sample(&alone, &back));
    }
    CHECK(n <= SAMPLE_MAX_SIZE && k_sample.max_size == SAMPLE_MAX_SIZE);
}

/** The largest Sample that the options allow fits the bound, and one byte less does not. */
static void test_buffer(void) {
    tpp_adapter_test_Sample m = vector_sample();
    uint8_t out[SAMPLE_MAX_SIZE + 8];
    uint32_t n = 0, exact = 0;
    CHECK(k_sample.encode(&m, out, sizeof out, &exact) == TPP_LINK_OK && k_sample.encode(&m, out, exact, &n) == TPP_LINK_OK && n == exact);
    CHECK(k_sample.encode(&m, out, exact - 1, &n) == TPP_LINK_E_BUFFER_TOO_SMALL && n == 0);
    CHECK(k_sample.encode(&m, out, 0, &n) == TPP_LINK_E_BUFFER_TOO_SMALL);
    CHECK(k_sample.encode(NULL, out, sizeof out, &n) == TPP_LINK_E_INVALID_ARGUMENT);
    CHECK(k_sample.encode(&m, NULL, 4, &n) == TPP_LINK_E_INVALID_ARGUMENT);
    CHECK(k_sample.encode(&m, out, sizeof out, NULL) == TPP_LINK_E_INVALID_ARGUMENT);
}

/** A message outside the bounds of the proto: the encoder stops at MAX_SIZE, whatever the buffer holds. */
static void test_bound(void) {
    acme_thermo_v1_ReplayReadingsRequest r = acme_thermo_v1_ReplayReadingsRequest_init_zero;
    tpp_adapter_test_Inner in = tpp_adapter_test_Inner_init_zero;
    uint8_t out[32];
    uint32_t n = 99;
    r.count = 60; memset(out, 0xa5, sizeof out);
    CHECK(k_replay.encode(&r, out, sizeof out, &n) == TPP_LINK_OK && n == 2 && out[0] == 0x08 && out[1] == 60);
    r.count = 1000000; /* three bytes of varint: 4 with the tag, above the bound 2 */
    memset(out, 0xa5, sizeof out);
    CHECK(k_replay.encode(&r, out, sizeof out, &n) == TPP_LINK_E_BUFFER_TOO_SMALL && n == 0);
    for (unsigned i = REPLAY_REQUEST_MAX_SIZE; i < sizeof out; i++) CHECK(out[i] == 0xa5);
    in.delta = 1000; in.on = true; memset(out, 0xa5, sizeof out); /* 5 bytes against the bound 3 */
    CHECK(k_inner_small.encode(&in, out, sizeof out, &n) == TPP_LINK_E_BUFFER_TOO_SMALL);
    for (unsigned i = 3; i < sizeof out; i++) CHECK(out[i] == 0xa5);
    {
        acme_thermo_v1_PublishReadingRequest p = acme_thermo_v1_PublishReadingRequest_init_zero;
        acme_thermo_v1_PublishReadingRequest back = acme_thermo_v1_PublishReadingRequest_init_zero;
        p.has_reading = true; p.reading.centi_celsius = 2150; p.reading.has_uptime = true; p.reading.uptime.seconds = 5; p.reading.uptime.nanos = 250000000;
        CHECK(k_publish.encode(&p, out, PUBLISH_MAX_SIZE, &n) == TPP_LINK_OK);
        CHECK(k_publish.decode(out, n, &back) == TPP_LINK_OK && back.reading.centi_celsius == 2150 && back.reading.uptime.nanos == 250000000);
    }
    {
        acme_thermo_v1_ConfigureReportingRequest c = acme_thermo_v1_ConfigureReportingRequest_init_zero, back = acme_thermo_v1_ConfigureReportingRequest_init_zero;
        c.has_interval = true; c.interval.seconds = 60; c.interval.nanos = 100000000;
        CHECK(k_configure.encode(&c, out, CONFIGURE_MAX_SIZE, &n) == TPP_LINK_OK);
        CHECK(k_configure.decode(out, n, &back) == TPP_LINK_OK && back.interval.seconds == 60 && back.interval.nanos == 100000000);
    }
}

/** Bad bytes are INVALID_ARGUMENT, the message is zero afterwards and nothing is written past the struct. */
static void check_bad(const char *what, const uint8_t *bytes, uint32_t n) {
    struct { tpp_adapter_test_Sample m; uint8_t guard[64]; } box;
    memset(&box, 0xa5, sizeof box);
    if (k_sample.decode(bytes, n, &box.m) != TPP_LINK_E_INVALID_ARGUMENT) { printf("FAILED: %s is not INVALID_ARGUMENT\n", what); failures++; }
    for (unsigned i = 0; i < sizeof box.guard; i++) CHECK(box.guard[i] == 0xa5);
    for (unsigned i = 0; i < sizeof box.m; i++) CHECK(((const uint8_t *)&box.m)[i] == 0);
}

/** Decode of bad input, and of unusual but good input. */
static void test_decode(void) {
    static const uint8_t cut_varint[] = {0x08, 0x80};
    static const uint8_t past_end[] = {0x2a, 0x05, 'a', 'b'};
    static const uint8_t long_string[] = {0x2a, 0x14, 'a','a','a','a','a','a','a','a','a','a','a','a','a','a','a','a','a','a','a','a'};
    static const uint8_t long_bytes[] = {0x32, 0x09, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    static const uint8_t six_values[] = {0x3a, 0x06, 1, 2, 3, 4, 5, 6};
    static const uint8_t three_items[] = {0x4a, 0x02, 0x08, 0x02, 0x4a, 0x02, 0x08, 0x02, 0x4a, 0x02, 0x08, 0x02};
    static const uint8_t wrong_wire[] = {0x0a, 0x00};
    static const uint8_t cut_nested[] = {0x42, 0x04, 0x08};
    static const uint8_t unknown[] = {0x78, 0x05, 0x08, 0x07};
    struct { tpp_adapter_test_Sample m; uint8_t guard[16]; } box;
    check_bad("cut varint", cut_varint, sizeof cut_varint);
    check_bad("length past the end", past_end, sizeof past_end);
    check_bad("string above its array", long_string, sizeof long_string);
    check_bad("bytes above their array", long_bytes, sizeof long_bytes);
    check_bad("six packed values", six_values, sizeof six_values);
    check_bad("three items", three_items, sizeof three_items);
    check_bad("wrong wire type", wrong_wire, sizeof wrong_wire);
    check_bad("cut nested message", cut_nested, sizeof cut_nested);
    memset(&box, 0xff, sizeof box);
    CHECK(k_sample.decode(unknown, sizeof unknown, &box.m) == TPP_LINK_OK && box.m.id == 7 && box.m.items_count == 0 && !box.m.has_inner);
    memset(&box, 0xff, sizeof box);
    CHECK(k_sample.decode(NULL, 0, &box.m) == TPP_LINK_OK && box.m.id == 0 && box.m.name[0] == 0 && box.m.values_count == 0);
    CHECK(k_sample.decode(NULL, 3, &box.m) == TPP_LINK_E_INVALID_ARGUMENT);
    CHECK(k_sample.decode(unknown, sizeof unknown, NULL) == TPP_LINK_E_INVALID_ARGUMENT);
}

/** A struct that nanopb cannot encode (a string without its NUL) is INVALID_ARGUMENT, not BUFFER_TOO_SMALL. */
static void test_invalid_encode(void) {
    tpp_adapter_test_Sample m = vector_sample();
    uint8_t out[SAMPLE_MAX_SIZE * 2];
    uint32_t n = 0;
    memset(m.name, 'x', sizeof m.name);
    CHECK(k_sample.encode(&m, out, sizeof out, &n) == TPP_LINK_E_INVALID_ARGUMENT && n == 0);
    CHECK(k_sample.encode(&m, out, 3, &n) == TPP_LINK_E_INVALID_ARGUMENT);
}

/** A message with no fields: zero bytes, with a one-byte scratch or none. */
static void test_nothing(void) {
    tpp_adapter_test_Nothing m = tpp_adapter_test_Nothing_init_zero;
    uint8_t out[1];
    uint32_t n = 7;
    CHECK(k_nothing.max_size == 0 && k_nothing.encode(&m, out, sizeof out, &n) == TPP_LINK_OK && n == 0);
    CHECK(k_nothing.encode(&m, NULL, 0, &n) == TPP_LINK_OK && n == 0);
    CHECK(k_nothing.decode(out, 0, &m) == TPP_LINK_OK);
}

/** Prints the sizes of nanopb next to the generated bounds of the starter (the table of README.md). */
static void print_sizes(void) {
    printf("sizes: PublishReadingRequest %d/%u ConfigureReportingRequest %d/%u ReplayReadingsRequest %d/%u ReplayReadingsResponse %d/%u Sample %d/%u\n",
           (int)acme_thermo_v1_PublishReadingRequest_size, PUBLISH_MAX_SIZE, (int)acme_thermo_v1_ConfigureReportingRequest_size, CONFIGURE_MAX_SIZE,
           (int)acme_thermo_v1_ReplayReadingsRequest_size, REPLAY_REQUEST_MAX_SIZE, (int)acme_thermo_v1_ReplayReadingsResponse_size, REPLAY_RESPONSE_MAX_SIZE,
           (int)tpp_adapter_test_Sample_size, SAMPLE_MAX_SIZE);
}

/** Runs the checks. */
int main(void) {
    test_round_trip();
    test_buffer();
    test_bound();
    test_decode();
    test_invalid_encode();
    test_nothing();
    print_sizes();
    printf(failures == 0 ? "c_test: all checks passed\n" : "c_test: %d checks FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
