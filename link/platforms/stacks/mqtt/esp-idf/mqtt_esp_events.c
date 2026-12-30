// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/esp-idf/mqtt_esp_events.c
 * NOT RUN, NOT COMPILED. The events of the MQTT client port over esp-mqtt (see
 * mqtt_esp.c, whose notes 1 to 3 hold here too): the handler that the event task of
 * esp-mqtt calls copies each event into the ring of the client, and tpp_mqtt_ops.next
 * takes them out in the link's task. Every name of esp-mqtt is from memory, as in
 * mqtt_esp.c.
 * @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/mqtt/esp-idf/events.h"
#include "link/platforms/stacks/mqtt/esp-idf/mqtt_esp.h"
#include "tpp/link/codes.h"

/// The free slot at the tail of the ring, for the event task of esp-mqtt to fill (commit
/// makes it visible). A full ring loses the event: the loop of the application is too
/// slow. @param e the client @return the slot, or NULL when the ring is full
static struct tpp_emq_event *slot(struct tpp_emq *e) {
    struct tpp_emq_event *s = NULL;
    xSemaphoreTake(e->lock, portMAX_DELAY);
    if (e->count < TPP_EMQ_EVENTS) {
        s = &e->ring[(e->head + e->count) % TPP_EMQ_EVENTS];
    }
    xSemaphoreGive(e->lock);
    return s;
}

/** Makes the event that the MQTT task wrote at the tail of the ring visible to the link's
 * task (under the lock). @param e the client */
static void commit(struct tpp_emq *e) {
    xSemaphoreTake(e->lock, portMAX_DELAY);
    e->count++;
    xSemaphoreGive(e->lock);
}

void tpp_emq_on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    struct tpp_emq *e = (struct tpp_emq *)arg;
    esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)data;
    struct tpp_emq_event *s = slot(e);
    (void)base;
    if (s == NULL) {
        return;
    }
    memset(&s->ev, 0, sizeof s->ev);
    switch ((esp_mqtt_event_id_t)id) {
        case MQTT_EVENT_CONNECTED: /* the CONNACK was a success; the properties are in
                                      ev->property (MQTT 5), from memory */
            s->ev.kind = TPP_MQTT_EV_CONNACK;
            if (ev->property != NULL) {
                s->ev.connack.present = TPP_MQTT_HAS_RECEIVE_MAX |
                                        TPP_MQTT_HAS_MAX_PACKET | TPP_MQTT_HAS_MAX_QOS |
                                        TPP_MQTT_HAS_WILDCARD;
                s->ev.connack.receive_max = ev->property->receive_maximum,
                s->ev.connack.max_packet = ev->property->max_packet_size;
                s->ev.connack.max_qos = ev->property->max_qos,
                s->ev.connack.wildcard = ev->property->wildcard_subscribe_available;
                if (ev->property->max_packet_size == 0u) {
                    s->ev.connack.present &= ~TPP_MQTT_HAS_MAX_PACKET;
                }
            }
            break;
        case MQTT_EVENT_SUBSCRIBED:
            s->ev.kind = TPP_MQTT_EV_SUBACK,
            s->ev.reason =
                ev->data_len > 0
                    ? (uint8_t)ev->data[0]
                    : 0x80u; /* the reason codes of a SUBACK are in data (from memory) */
            break;
        case MQTT_EVENT_PUBLISHED:
            s->ev.kind = TPP_MQTT_EV_PUBACK,
            s->ev.id =
                (uint32_t)ev->msg_id; /* the reason code of a PUBACK is not given: 0 */
            break;
        case MQTT_EVENT_DATA:
            if (ev->total_data_len > TPP_EMQ_UNIT_MAX ||
                ev->topic_len > TPP_EMQ_TOPIC_MAX) {
                if (ev->current_data_offset != 0) {
                    return; /* the first piece said LOST already */
                }
                s->ev.kind = TPP_MQTT_EV_LOST, s->ev.reason = 0x95u;
                break;
            }
            if (ev->current_data_offset == 0 && ev->topic_len > 0) {
                memcpy(s->topic, ev->topic, (size_t)ev->topic_len);
            }
            memcpy(s->payload + ev->current_data_offset, ev->data, (size_t)ev->data_len);
            if (ev->current_data_offset + ev->data_len < ev->total_data_len) {
                return; /* more pieces: the same slot is filled again */
            }
            s->ev.kind = TPP_MQTT_EV_MESSAGE,
            s->ev.id = ev->qos == 1 ? (uint32_t)ev->msg_id : 0u;
            s->ev.topic = s->topic, s->ev.topic_len = (uint32_t)ev->topic_len,
            s->ev.payload = s->payload, s->ev.payload_len = (uint32_t)ev->total_data_len;
            break;
        case MQTT_EVENT_DISCONNECTED:
        case MQTT_EVENT_ERROR:
            s->ev.kind = TPP_MQTT_EV_LOST,
            s->ev.reason = ev->error_handle != NULL
                               ? ev->error_handle->connect_return_code
                               : 0u; /* the DISCONNECT reason of the broker: not given
                                        (from memory) */
            break;
        default:
            return;
    }
    commit(e);
}

int32_t tpp_emq_next(void *u, tpp_mqtt_event *event) {
    struct tpp_emq *e = (struct tpp_emq *)u;
    static struct tpp_emq_event out;
    int32_t got = 0;
    xSemaphoreTake(e->lock, portMAX_DELAY);
    if (e->count > 0u) {
        out = e->ring[e->head]; /* a copy: the pointers of the event stay valid until the
                                   next call */
        out.ev.topic = out.topic, out.ev.payload = out.payload;
        e->head = (e->head + 1u) % TPP_EMQ_EVENTS, e->count--, got = 1;
    }
    xSemaphoreGive(e->lock);
    if (got == 0) {
        return 0;
    }
    *event = out.ev;
    if (event->kind == TPP_MQTT_EV_LOST &&
        e->client != NULL) { /* the connection is over: no outbox survives it */
        esp_mqtt_client_destroy(e->client);
        e->client = NULL;
    }
    return 1;
}
