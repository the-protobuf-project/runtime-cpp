// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/esp-idf/mqtt_esp.c
 * NOT RUN, NOT COMPILED. The MQTT client port (link/platforms/stacks/mqtt/mqtt.h) over esp-mqtt (mqtt_client.h of ESP-IDF, protocol 5). Every name of esp-mqtt below is from
 * memory: the headers are not on this machine, so nothing here was checked against them. What the port needs of esp-mqtt, to check first on a board:
 *  1. A QoS 1 PUBLISH must be acknowledged after the hand-over, not at once. esp-mqtt acknowledges a received QoS 1 PUBLISH itself after the event MQTT_EVENT_DATA (from memory),
 *     and a build that cannot turn that off breaks "the PUBACK follows the hand-over" of spec.md 4.7: tpp_mqtt_ops.ack is then a no-op and the guarantee is lost (the file says so
 *     again at ack). Newer versions may have a manual acknowledgement: use it there.
 *  2. esp-mqtt keeps a QoS 1 PUBLISH in its outbox until the PUBACK and may send it again after a reconnect (from memory). 4.7 forbids a unit outliving its connection: the port
 *     never lets esp-mqtt reconnect (disable_auto_reconnect, a fresh client for each connect), and destroys the client at each LOST, which empties the outbox.
 *  3. A message above the buffer of esp-mqtt arrives in pieces (current_data_offset, total_data_len); the port assembles it and drops one above TPP_EMQ_UNIT_MAX as LOST 0x95.
 * @ingroup link_stacks */
#include <stdio.h>
#include <string.h>

#include "esp_timer.h"
#include "freertos/task.h"
#include "link/platforms/stacks/mqtt/esp-idf/mqtt_esp.h"
#include "tpp/link/codes.h"

/// The free slot at the tail of the ring, for the event task of esp-mqtt to fill (commit makes it visible). A full ring loses the event: the loop of the application is too slow. @param e the client @return the slot, or NULL when the ring is full
static struct tpp_emq_event *slot(struct tpp_emq *e) {
    struct tpp_emq_event *s = NULL;
    xSemaphoreTake(e->lock, portMAX_DELAY);
    if (e->count < TPP_EMQ_EVENTS) {
        s = &e->ring[(e->head + e->count) % TPP_EMQ_EVENTS];
    }
    xSemaphoreGive(e->lock);
    return s;
}

/** Makes the event that the MQTT task wrote at the tail of the ring visible to the link's task (under the lock). @param e the client */
static void commit(struct tpp_emq *e) {
    xSemaphoreTake(e->lock, portMAX_DELAY);
    e->count++;
    xSemaphoreGive(e->lock);
}

/// The handler of esp-mqtt (event task): copies what the port needs out of the event. @param arg the client @param base the event base (unused) @param id the esp-mqtt event id @param data the esp-mqtt event
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    struct tpp_emq *e = (struct tpp_emq *)arg;
    esp_mqtt_event_handle_t ev = (esp_mqtt_event_handle_t)data;
    struct tpp_emq_event *s = slot(e);
    (void)base;
    if (s == NULL) {
        return;
    }
    memset(&s->ev, 0, sizeof s->ev);
    switch ((esp_mqtt_event_id_t)id) {
        case MQTT_EVENT_CONNECTED: /* the CONNACK was a success; the properties are in ev->property (MQTT 5), from memory */
            s->ev.kind = TPP_MQTT_EV_CONNACK;
            if (ev->property != NULL) {
                s->ev.connack.present = TPP_MQTT_HAS_RECEIVE_MAX | TPP_MQTT_HAS_MAX_PACKET | TPP_MQTT_HAS_MAX_QOS | TPP_MQTT_HAS_WILDCARD;
                s->ev.connack.receive_max = ev->property->receive_maximum, s->ev.connack.max_packet = ev->property->max_packet_size;
                s->ev.connack.max_qos = ev->property->max_qos, s->ev.connack.wildcard = ev->property->wildcard_subscribe_available;
                if (ev->property->max_packet_size == 0u) {
                    s->ev.connack.present &= ~TPP_MQTT_HAS_MAX_PACKET;
                }
            }
            break;
        case MQTT_EVENT_SUBSCRIBED:
            s->ev.kind = TPP_MQTT_EV_SUBACK,
            s->ev.reason = ev->data_len > 0 ? (uint8_t)ev->data[0] : 0x80u; /* the reason codes of a SUBACK are in data (from memory) */
            break;
        case MQTT_EVENT_PUBLISHED:
            s->ev.kind = TPP_MQTT_EV_PUBACK, s->ev.id = (uint32_t)ev->msg_id; /* the reason code of a PUBACK is not given: 0 */
            break;
        case MQTT_EVENT_DATA:
            if (ev->total_data_len > TPP_EMQ_UNIT_MAX || ev->topic_len > TPP_EMQ_TOPIC_MAX) {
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
            s->ev.kind = TPP_MQTT_EV_MESSAGE, s->ev.id = ev->qos == 1 ? (uint32_t)ev->msg_id : 0u;
            s->ev.topic = s->topic, s->ev.topic_len = (uint32_t)ev->topic_len, s->ev.payload = s->payload, s->ev.payload_len = (uint32_t)ev->total_data_len;
            break;
        case MQTT_EVENT_DISCONNECTED:
        case MQTT_EVENT_ERROR:
            s->ev.kind = TPP_MQTT_EV_LOST, s->ev.reason = ev->error_handle != NULL ? ev->error_handle->connect_return_code
                                                                                   : 0u; /* the DISCONNECT reason of the broker: not given (from memory) */
            break;
        default:
            return;
    }
    commit(e);
}

/** Port connect: starts an esp-mqtt client for MQTT 5 with Clean Start, the keep-alive and the credentials of p; InvalidArgument when one is running already or the broker name does not fit. @param u the client @param p the fields of the CONNECT @return TPP_LINK_OK, INVALID_ARGUMENT or IO */
static int32_t e_connect(void *u, const tpp_mqtt_params *p) {
    struct tpp_emq *e = (struct tpp_emq *)u;
    esp_mqtt_client_config_t cfg = {0};
    esp_mqtt5_connection_property_config_t prop = {0};
    if (e->client != NULL || p->broker == NULL || snprintf(e->uri, sizeof e->uri, "mqtt://%s", p->broker) >= (int)sizeof e->uri) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    snprintf(e->client_id, sizeof e->client_id, "%s", p->client_id);
    cfg.broker.address.uri = e->uri;
    cfg.credentials.client_id = e->client_id;
    cfg.credentials.username = p->user;
    cfg.credentials.authentication.password = (const char *)p->password; /* not kept by the port: esp-mqtt copies it (from memory) */
    cfg.session.protocol_ver = MQTT_PROTOCOL_V_5;
    cfg.session.keepalive = (int)p->keep_alive_s;
    cfg.session.disable_clean_session = false; /* Clean Start 1 */
    cfg.network.disable_auto_reconnect = true; /* the binding reconnects, with a fresh client */
    e->count = e->head = 0u;
    e->client = esp_mqtt_client_init(&cfg);
    if (e->client == NULL) {
        return TPP_LINK_E_IO;
    }
    prop.session_expiry_interval = 0, prop.receive_maximum = (uint16_t)p->receive_max, prop.topic_alias_maximum = 0;
    esp_mqtt5_client_set_connect_property(e->client, &prop);
    esp_mqtt_client_register_event(e->client, MQTT_EVENT_ANY, on_event, e);
    if (esp_mqtt_client_start(e->client) != ESP_OK) {
        esp_mqtt_client_destroy(e->client);
        e->client = NULL;
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}

/** Port subscribe: one filter at QoS 1 with No Local, so the link never hears its own messages; WouldBlock when esp-mqtt cannot queue it. @param u the client @param filter the topic filter @param len the bytes at filter @return TPP_LINK_OK, BAD_STATE, INVALID_ARGUMENT or WOULD_BLOCK */
static int32_t e_subscribe(void *u, const uint8_t *filter, uint32_t len) {
    struct tpp_emq *e = (struct tpp_emq *)u;
    char topic[TPP_EMQ_TOPIC_MAX + 1];
    esp_mqtt5_subscribe_property_config_t sub = {0};
    if (e->client == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (len > TPP_EMQ_TOPIC_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memcpy(topic, filter, len), topic[len] = '\0';
    sub.no_local_flag = true, sub.retain_as_published_flag = false, sub.retain_handle = 2; /* No Local 1, Retain As Published 0, Retain Handling 2 */
    esp_mqtt5_client_set_subscribe_property(e->client, &sub);
    return esp_mqtt_client_subscribe_single(e->client, topic, 1) >= 0 ? TPP_LINK_OK : TPP_LINK_E_WOULD_BLOCK;
}

/** Port publish: queues one QoS 1 message in esp-mqtt's outbox, which keeps it until its PUBACK; the message id goes to *id. @param u the client @param topic the topic name @param tn the bytes at topic @param payload the payload @param pn the bytes at payload @param id receives the message id @return TPP_LINK_OK, BAD_STATE, TOO_LARGE or WOULD_BLOCK */
static int32_t e_publish(void *u, const uint8_t *topic, uint32_t tn, const uint8_t *payload, uint32_t pn, uint32_t *id) {
    struct tpp_emq *e = (struct tpp_emq *)u;
    char t[TPP_EMQ_TOPIC_MAX + 1];
    int msg;
    if (e->client == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tn > TPP_EMQ_TOPIC_MAX) {
        return TPP_LINK_E_TOO_LARGE;
    }
    memcpy(t, topic, tn), t[tn] = '\0';
    msg = esp_mqtt_client_enqueue(e->client, t, (const char *)payload, (int)pn, 1, 0,
                                  true); /* QoS 1, RETAIN 0, store: the outbox keeps it until the PUBACK (see 2 above) */
    if (msg < 0) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    *id = (uint32_t)msg;
    return TPP_LINK_OK;
}

/** Port acknowledge: nothing to do, because esp-mqtt sends the PUBACK of a received message itself. @param u the client (unused) @param id the packet identifier (unused) @return TPP_LINK_OK */
static int32_t e_ack(void *u, uint32_t id) {
    (void)u, (void)id;
    return TPP_LINK_OK; /* esp-mqtt acknowledged at once (see 1 above): a build with a manual acknowledgement sends the PUBACK of id here */
}

/** Port next event: takes the oldest event of the ring; 1 with *event filled, 0 when the ring is empty. @param u the client @param event receives the event @return 1 or 0 */
static int32_t e_next(void *u, tpp_mqtt_event *event) {
    struct tpp_emq *e = (struct tpp_emq *)u;
    static struct tpp_emq_event out;
    int32_t got = 0;
    xSemaphoreTake(e->lock, portMAX_DELAY);
    if (e->count > 0u) {
        out = e->ring[e->head]; /* a copy: the pointers of the event stay valid until the next call */
        out.ev.topic = out.topic, out.ev.payload = out.payload;
        e->head = (e->head + 1u) % TPP_EMQ_EVENTS, e->count--, got = 1;
    }
    xSemaphoreGive(e->lock);
    if (got == 0) {
        return 0;
    }
    *event = out.ev;
    if (event->kind == TPP_MQTT_EV_LOST && e->client != NULL) { /* the connection is over: no outbox survives it */
        esp_mqtt_client_destroy(e->client);
        e->client = NULL;
    }
    return 1;
}

/** Port wait: sleeps until until_ms, at most 20 ms at a time, because the events arrive from esp-mqtt's own task and are polled. @param u the client (unused) @param until_ms the time to wake at, in e_now (UINT64_MAX: for ever) @return TPP_LINK_OK */
static int32_t e_wait(void *u, uint64_t until_ms) {
    const int64_t left = (int64_t)until_ms - (esp_timer_get_time() / 1000);
    (void)u;
    vTaskDelay(until_ms == UINT64_MAX || left > 20 ? pdMS_TO_TICKS(20)
               : left < 1                          ? 0
                                                   : pdMS_TO_TICKS((uint32_t)left)); /* polls: the events come from another task */
    return TPP_LINK_OK;
}

/** Port wake: not supported; the 20 ms poll of e_wait stands in for it. @param u the client (unused) @return TPP_LINK_E_UNSUPPORTED */
static int32_t e_wake(void *u) {
    (void)u;
    return TPP_LINK_E_UNSUPPORTED;
}

/** Port close: destroys the client and drops the events that were not taken. @param u the client */
static void e_close(void *u) {
    struct tpp_emq *e = (struct tpp_emq *)u;
    if (e->client != NULL) {
        esp_mqtt_client_destroy(e->client);
    }
    e->client = NULL, e->count = e->head = 0u;
}

/** Port disconnect: closes the client; esp-mqtt sends its own DISCONNECT, so reason is not used. @param u the client @param reason the reason code (unused) */
static void e_disconnect(void *u, uint32_t reason) {
    (void)reason; /* esp-mqtt sends its own DISCONNECT (0x00) on stop; a reason code cannot be chosen (from memory) */
    e_close(u);
}

/** Port clock: milliseconds since the chip started. @param u the client (unused) @return the milliseconds */
static uint64_t e_now(void *u) {
    (void)u;
    return (uint64_t)(esp_timer_get_time() / 1000);
}

void tpp_emq_ops(struct tpp_emq *e, tpp_mqtt_ops *ops) {
    memset(e, 0, sizeof *e);
    e->lock = xSemaphoreCreateMutexStatic(&e->lock_storage);
    *ops = (tpp_mqtt_ops){sizeof *ops, TPP_LINK_ABI_VERSION, e, e_connect, e_subscribe, e_publish, e_ack, e_next, e_wait, e_wake, e_disconnect, e_close, e_now};
}
