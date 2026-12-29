// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/client/codec_broker_test.cc The codec of the minimal MQTT client, what a broker sends: the CONNACK with every property, the properties of every type that a broker may add (skipped by their type), the
 * refusals (a property twice, an unknown one, a Topic Alias, QoS 2, a wildcard in a topic name), and every cut and every changed byte of every packet. @ingroup link_stacks */
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "link/platforms/stacks/mqtt/client/peer.h"
#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

namespace {

using Bytes = std::vector<uint8_t>;

/// A PUBLISH as the broker would send it, with these fields.
Bytes Pub(uint32_t qos, const Bytes &props, const char *topic = "tpp/link/d/to-device", uint32_t id = 3, uint32_t dup = 0, uint32_t retain = 0) {
    Bytes b(512);
    const int32_t n = tpp_mqtt_peer_enc_publish(b.data(), 512, qos, id, reinterpret_cast<const uint8_t *>(topic), static_cast<uint32_t>(std::strlen(topic)),
                                                reinterpret_cast<const uint8_t *>("hello"), 5, props.data(), static_cast<uint32_t>(props.size()), dup, retain);
    EXPECT_GT(n, 0);
    b.resize(static_cast<size_t>(n));
    return b;
}

/// Decodes b from a buffer of exactly its size, so the sanitizers see a read past its end.
int32_t Dec(const Bytes &b, tpp_mqtt_event *ev) {
    static Bytes exact;
    exact = Bytes(b);  // an exact allocation, kept for the pointers of the event: a read past the end is found by the sanitizers
    return tpp_mqtt_decode(exact.data(), static_cast<uint32_t>(exact.size()), ev);
}

Bytes Connack(const tpp_mqtt_connack &c, uint32_t sp = 0, const Bytes &extra = {}) {
    Bytes b(128);
    const int32_t n = tpp_mqtt_peer_enc_connack(b.data(), 128, &c, sp, extra.data(), static_cast<uint32_t>(extra.size()));
    EXPECT_GT(n, 0);
    b.resize(static_cast<size_t>(n));
    return b;
}

TEST(Connack, EveryPropertyOfTheBinding) {
    tpp_mqtt_connack c = {0, 0x3F, 16, 4096, 1, 0, 30, 10};
    tpp_mqtt_event ev;
    ASSERT_EQ(Dec(Connack(c), &ev), TPP_MQTT_EV_CONNACK);
    EXPECT_EQ(ev.connack.present, 0x3Fu);
    EXPECT_EQ(ev.connack.receive_max, 16u);
    EXPECT_EQ(ev.connack.max_packet, 4096u);
    EXPECT_EQ(ev.connack.max_qos, 1u);
    EXPECT_EQ(ev.connack.wildcard, 0u);
    EXPECT_EQ(ev.connack.keep_alive, 30u);
    EXPECT_EQ(ev.connack.alias_max, 10u);
    c = {0x87, 0, 0, 0, 0, 0, 0, 0};
    ASSERT_EQ(Dec(Connack(c), &ev), TPP_MQTT_EV_CONNACK);
    EXPECT_EQ(ev.reason, 0x87u);
    EXPECT_EQ(ev.connack.present, 0u);
    c = {0, TPP_MQTT_HAS_RECEIVE_MAX, 0, 0, 0, 0, 0, 0};
    ASSERT_EQ(Dec(Connack(c), &ev), TPP_MQTT_EV_CONNACK);  // a Receive Maximum of 0 is told, not refused here: the driver refuses it
    EXPECT_EQ(ev.connack.receive_max, 0u);
}

TEST(Connack, Refusals) {
    tpp_mqtt_event ev;
    tpp_mqtt_connack c = {};
    EXPECT_EQ(Dec(Connack(c, 1), &ev), TPP_MQTT_E_PROTOCOL);   // Session Present with Clean Start 1
    c.present = TPP_MQTT_HAS_MAX_QOS;
    c.max_qos = 2;
    EXPECT_EQ(Dec(Connack(c), &ev), TPP_MQTT_E_PROTOCOL);      // Maximum QoS is 0 or 1 when it is sent
    c = {};
    EXPECT_EQ(Dec(Connack(c, 0, {0x21, 0, 5, 0x21, 0, 6}), &ev), TPP_MQTT_E_PROTOCOL);  // Receive Maximum twice
    EXPECT_EQ(Dec(Connack(c, 0, {0x7E, 1}), &ev), TPP_MQTT_E_MALFORMED);  // an identifier that no property has
    EXPECT_EQ(Dec(Connack(c, 0, {0x21, 0}), &ev), TPP_MQTT_E_MALFORMED);  // a cut value
    EXPECT_EQ(Dec(Connack(c, 0, {0x26, 0, 1, 'a', 0, 1, 'b', 0x26, 0, 1, 'a', 0, 1, 'b'}), &ev), TPP_MQTT_EV_CONNACK);  // User Property may repeat
}

TEST(Publish, EveryPropertyTypeIsSkippedByItsType) {
    const Bytes props = {0x01, 1,                       // Payload Format Indicator (byte)
                         0x02, 0, 0, 1, 0,              // Message Expiry Interval (four bytes)
                         0x03, 0, 2, 't', 'x',          // Content Type (string)
                         0x08, 0, 1, 'r',               // Response Topic (string)
                         0x09, 0, 2, 1, 2,              // Correlation Data (binary)
                         0x0B, 0x80, 0x01,              // Subscription Identifier (variable byte integer)
                         0x26, 0, 1, 'k', 0, 1, 'v',    // User Property (pair)
                         0x26, 0, 1, 'k', 0, 0};        // a second one
    tpp_mqtt_event ev;
    ASSERT_EQ(Dec(Pub(1, props), &ev), TPP_MQTT_EV_MESSAGE);
    EXPECT_EQ(ev.id, 3u);
    EXPECT_EQ(std::string(reinterpret_cast<const char *>(ev.payload), ev.payload_len), "hello");
    ASSERT_EQ(Dec(Pub(0, {}), &ev), TPP_MQTT_EV_MESSAGE);
    EXPECT_EQ(ev.id, 0u);
    ASSERT_EQ(Dec(Pub(1, {}, "t", 3, 1, 1), &ev), TPP_MQTT_EV_MESSAGE);  // DUP and RETAIN are told to nobody and refused by nobody
}

TEST(Publish, Refusals) {
    tpp_mqtt_event ev;
    EXPECT_EQ(Dec(Pub(2, {}), &ev), TPP_MQTT_E_PROTOCOL);                    // QoS 2: the subscription asked for 1 at most
    EXPECT_EQ(Dec(Pub(1, {0x23, 0, 1}), &ev), TPP_MQTT_E_PROTOCOL);          // a Topic Alias: Topic Alias Maximum was 0
    EXPECT_EQ(Dec(Pub(1, {}, ""), &ev), TPP_MQTT_E_PROTOCOL);                // an empty name and no alias
    EXPECT_EQ(Dec(Pub(1, {}, "a/+/b"), &ev), TPP_MQTT_E_PROTOCOL);           // a name has no wildcard
    EXPECT_EQ(Dec(Pub(1, {}, "a/#"), &ev), TPP_MQTT_E_PROTOCOL);
    EXPECT_EQ(Dec(Pub(1, {}, "a", 0), &ev), TPP_MQTT_E_MALFORMED);           // a packet identifier of 0
    EXPECT_EQ(Dec(Pub(1, {0x01, 1, 0x01, 0}), &ev), TPP_MQTT_E_PROTOCOL);    // a property twice
    Bytes q3 = Pub(1, {});
    q3[0] |= 0x06;
    EXPECT_EQ(Dec(q3, &ev), TPP_MQTT_E_MALFORMED);                           // QoS 3
}

TEST(Other, SubackPubackDisconnectPingresp) {
    tpp_mqtt_event ev;
    Bytes b(32);
    b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_suback(b.data(), 32, 7, 0x01)));
    ASSERT_EQ(Dec(b, &ev), TPP_MQTT_EV_SUBACK);
    EXPECT_EQ(ev.id, 7u);
    EXPECT_EQ(ev.reason, 1u);
    for (int lf = 0; lf < 2; lf++) {
        b.assign(32, 0);
        b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_puback(b.data(), 32, 9, 0x10, lf)));
        ASSERT_EQ(Dec(b, &ev), TPP_MQTT_EV_PUBACK);
        EXPECT_EQ(ev.reason, 0x10u);
    }
    b.assign(32, 0);
    b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_puback(b.data(), 32, 9, 0, 1)));
    ASSERT_EQ(Dec(b, &ev), TPP_MQTT_EV_PUBACK);  // the long form with reason 0
    for (int s = 0; s < 2; s++) {
        b.assign(32, 0);
        b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_disconnect(b.data(), 32, 0x8E, s)));
        ASSERT_EQ(Dec(b, &ev), TPP_MQTT_EV_LOST);
        EXPECT_EQ(ev.reason, 0x8Eu);
    }
    b.assign(32, 0);
    b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_pingresp(b.data(), 32)));
    EXPECT_EQ(Dec(b, &ev), TPP_MQTT_PONG);
    const Bytes bad = {0xD0, 0x01, 0x00}, auth = {0xF0, 0x00}, sub = {0x82, 0x00};
    EXPECT_EQ(Dec(bad, &ev), TPP_MQTT_E_MALFORMED);
    EXPECT_EQ(Dec(auth, &ev), TPP_MQTT_E_PROTOCOL);
    EXPECT_EQ(Dec(sub, &ev), TPP_MQTT_E_PROTOCOL);  // a packet that only a client sends
}

TEST(Everything, CutAndChangedAtEveryPosition) {
    const tpp_mqtt_connack c = {0, 0x3F, 16, 4096, 1, 1, 30, 10};
    std::vector<Bytes> all = {Connack(c), Pub(1, {0x26, 0, 1, 'k', 0, 1, 'v'}), Pub(0, {})};
    Bytes b(32);
    b.resize(static_cast<size_t>(tpp_mqtt_peer_enc_suback(b.data(), 32, 7, 1)));
    all.push_back(b);
    for (const Bytes &p : all) {
        tpp_mqtt_event ev;
        for (size_t n = 0; n < p.size(); n++) {
            EXPECT_LT(Dec(Bytes(p.begin(), p.begin() + static_cast<long>(n)), &ev), 0) << "cut " << n;  // a shorter packet is never accepted
        }
        for (size_t i = 0; i < p.size(); i++) {
            for (int bit = 0; bit < 8; bit++) {
                Bytes q = p;
                q[i] = static_cast<uint8_t>(q[i] ^ (1u << bit));
                (void)Dec(q, &ev);  // an error or a result; the sanitizers watch the reads
            }
        }
    }
}

}  // namespace
