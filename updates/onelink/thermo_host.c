// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/thermo_host.c The host side of the Thermometer (thermo_host.h):
 * the generated service of the role host over the codecs of thermo_codecs.h.
 * @ingroup updates_onelink */
#include "thermo_host.h"

#include <string.h>

#include "acme/thermo/v1/Thermometer.service.h"
#include "thermo_codecs.h"

/** The host side of the Thermometer: the generated service, what it has seen and the hook
 * of the replay items. */
struct thermo_host {
    thermo_link svc;       /**< the generated service object */
    thermo_seen seen;      /**< what has been seen */
    thermo_item_hook hook; /**< called for each item of a replay, or NULL */
    void *hook_user;       /**< given to the hook */
};

uint32_t thermo_host_size(void) {
    return (uint32_t)((sizeof(thermo_host) + 7u) & ~(size_t)7u);
}

/** PublishReading arrived: counts it. @param user the host side @param m the message
 * @param now_ms the clock @return TPP_LINK_OK */
static int32_t on_reading(void *user, const acme_thermo_v1_PublishReadingRequest *m,
                          uint64_t now_ms) {
    (void)m, (void)now_ms;
    ((thermo_host *)user)->seen.readings++;
    return TPP_LINK_OK;
}

/** ConfigureReporting ended: keeps its status and the interval the device uses, in ms.
 * @param user the host side @param status the status of the call @param rep the reply, or
 * null @param now_ms the clock */
static void on_configured(void *user, int32_t status,
                          const acme_thermo_v1_ConfigureReportingResponse *rep,
                          uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    (void)now_ms;
    h->seen.configure_status = status;
    h->seen.interval_ms =
        rep != NULL
            ? (uint32_t)(rep->interval.seconds * 1000 + rep->interval.nanos / 1000000)
            : 0u;
}

/** A replay item arrived: it is counted, and must be the next value of the ring of the
 * device, one more than the one before. @param user the host side @param call_id the call
 * @param item the item @param now_ms the clock @return TPP_LINK_OK */
static int32_t on_item(void *user, uint32_t call_id,
                       const acme_thermo_v1_ReplayReadingsResponse *item,
                       uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    const int32_t v = item->reading.centi_celsius;
    (void)call_id, (void)now_ms;
    if (h->seen.items == 0u) {
        h->seen.first = v, h->seen.ordered = 1u;
    } else if (v != h->seen.last + 1) {
        h->seen.ordered = 0u;
    }
    h->seen.last = v;
    h->seen.items++;
    if (h->hook != NULL) {
        h->hook(h->hook_user, h->seen.items);
    }
    return TPP_LINK_OK;
}

/** ReplayReadings ended: keeps its status. @param user the host side @param status the
 * status of the call @param now_ms the clock */
static void on_replayed(void *user, int32_t status, uint64_t now_ms) {
    (void)now_ms;
    ((thermo_host *)user)->seen.replay_status = status;
}

int32_t thermo_host_attach(tpp_link_hub *hub, void *memory, uint32_t len,
                           thermo_host **out) {
    thermo_host *h = (thermo_host *)memory;
    int32_t rc;
    if (hub == NULL || memory == NULL || out == NULL || len < thermo_host_size() ||
        ((uintptr_t)memory & 7u) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(memory, 0, thermo_host_size());
    h->seen.replay_status = h->seen.configure_status = -1;
    rc = thermo_link_attach(hub, &h->svc);
    if (rc == TPP_LINK_OK) {
        *out = h;
    }
    return rc;
}

int32_t thermo_host_use(thermo_host *h, tpp_link *link, thermo_item_hook hook,
                        void *hook_user) {
    int32_t rc = thermo_link_use(&h->svc, link, &g_codecs);
    h->hook = hook, h->hook_user = hook_user;
    return rc != TPP_LINK_OK ? rc
                             : thermo_link_on_publish_reading(&h->svc, on_reading, h);
}

int32_t thermo_host_configure(thermo_host *h, uint32_t interval_ms, uint64_t now_ms) {
    acme_thermo_v1_ConfigureReportingRequest req;
    memset(&req, 0, sizeof req);
    req.has_interval = true;
    req.interval.seconds = (int64_t)(interval_ms / 1000u),
    req.interval.nanos = (int32_t)(interval_ms % 1000u * 1000000u);
    h->seen.configure_status = -1;
    return thermo_link_configure_reporting(&h->svc, &req, on_configured, h, 0u, NULL,
                                           now_ms);
}

int32_t thermo_host_replay(thermo_host *h, int32_t count, uint64_t now_ms) {
    acme_thermo_v1_ReplayReadingsRequest req;
    req.count = count;
    h->seen.replay_status = -1, h->seen.items = 0u;
    return thermo_link_replay_readings(&h->svc, &req, on_item, on_replayed, h, 0u, NULL,
                                       now_ms);
}

thermo_seen thermo_host_seen_get(const thermo_host *h) {
    return h->seen;
}
