// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/onelink_test.c The updates library on ONE link with a product's
   service: the device holds the Thermometer and the updates service of a combined run (13
   names, Updates on ids 35 to 44, channels 4 to 6), the host calls the Thermometer and
   runs an update to the end, and a ReplayReadings stream runs WHILE UploadImage runs. The
   overlap is made by a gate on the device's progress (thermo_gate_update), not by a
   delay: item k of the replay leaves only after the device holds k/6 of the image, so
   every item arrives inside the upload. @ingroup updates_onelink */
#include <stdio.h>
#include <string.h>

#include "link.table.h"
#include "rig.h"
#include "tpp/updates/run.h"
#include "updates/tests/check.h"

#define ITEMS 5u
#define IMAGE 3072u
#define BOUND 20000u

static ol_rig R;
static uint32_t seen_n, seen_offset[ITEMS + 1u], seen_state[ITEMS + 1u];

/* The device's own progress at the moment the host takes item k of the replay. */
static void on_item(void *user, uint32_t item) {
    const tpp_updates_status st = scen_status(&((ol_rig *)user)->s);
    if (item <= ITEMS) {
        seen_offset[item] = st.offset, seen_state[item] = st.state;
    }
    seen_n = item;
}

/** Steps the rig until done() is true, at most BOUND steps. */
static void until(int32_t (*done)(void)) {
    uint64_t now;
    for (uint32_t i = 0u; i < BOUND && !done(); i++) {
        (void)ol_step(&R, &now);
    }
}

/** True when the host's ConfigureReporting ended. */
static int32_t configured(void) {
    return thermo_host_seen_get(R.thh).configure_status != -1;
}
/** True when the host's ReplayReadings ended. */
static int32_t replayed(void) {
    return thermo_host_seen_get(R.thh).replay_status != -1;
}
/** True when the host saw at least three readings. */
static int32_t published(void) {
    return thermo_host_seen_get(R.thh).readings >= 3u;
}

/** Reads the new image of the rig, for the updater. */
static int32_t read_image(void *user, uint32_t offset, uint8_t *buf, uint32_t len) {
    memcpy(buf, ((const ol_rig *)user)->s.new_img + offset, len);
    return 0;
}

/* The refusals of Link in the two ends are what a healthy link has: none of these
 * happened. */
static void no_refusals(const tpp_link_conn *c, const char *end) {
    tpp_link_counters k = {TPP_LINK_HEAD(tpp_link_counters)};
    CHECK(tpp_link_get_counters(tpp_link_conn_link(c), &k) == TPP_LINK_OK);
    if (k.refused_busy + k.refused_unknown_id + k.refused_no_handler +
            k.refused_unsupported + k.refused_malformed + k.refused_too_large +
            k.refused_not_open !=
        0u) {
        (void)printf(
            "refusals at the %s: busy %u unknown_id %u no_handler %u unsupported %u "
            "malformed %u too_large %u not_open %u\n",
            end, k.refused_busy, k.refused_unknown_id, k.refused_no_handler,
            k.refused_unsupported, k.refused_malformed, k.refused_too_large,
            k.refused_not_open);
    }
    CHECK(k.refused_busy + k.refused_unknown_id + k.refused_no_handler +
              k.refused_unsupported + k.refused_malformed + k.refused_too_large +
              k.refused_not_open ==
          0u);
}

/* The update of the rig, to the end: apply, confirm in the trial. */
static tpp_updates_attempt update(void) {
    tpp_updates_run c;
    tpp_updates_attempt rec;
    memset(&c, 0, sizeof c);
    memset(&rec, 0, sizeof rec);
    c.struct_size = (uint32_t)sizeof c, c.abi_version = TPP_UPDATES_ABI_VERSION,
    c.attempt_id = R.s.attempt, c.body = R.s.body, c.signature = R.s.sig,
    c.key_id = FAKE_KEY_ID;
    c.image.size = R.s.new_size, c.image.user = &R, c.image.read = read_image,
    c.apply = 1u, c.in_trial = TPP_UPDATES_IN_TRIAL_CONFIRM, c.total_ms = 600000u,
    c.segment_ms = 60000u;
    CHECK(tpp_updates_host_run(R.hs, &c, &rec) == 0);
    return rec;
}

/* Both services open one session on the one table: the 13 names are agreed at both ends.
 */
static void table_agrees(void) {
    tpp_link_peer_info a = {TPP_LINK_HEAD(tpp_link_peer_info)},
                       b = {TPP_LINK_HEAD(tpp_link_peer_info)};
    CHECK(ol_open(&R, IMAGE, 0, NULL) == 0);
    CHECK(ol_wait_open(&R, 5000u));
    CHECK(LINK_TABLE_N == 13u && LINK_TABLE_CHANNELS_NEEDED == 7u);
    CHECK(tpp_link_get_peer_info(tpp_link_conn_link(&R.dev_conn), &a) == TPP_LINK_OK &&
          tpp_link_get_peer_info(tpp_link_conn_link(&R.host_conn), &b) == TPP_LINK_OK);
    CHECK(a.agreed_names == LINK_TABLE_N && b.agreed_names == LINK_TABLE_N &&
          a.schemas_equal == 1u && b.schemas_equal == 1u);
}

/* The Thermometer answers on its own ids: a call, a refused value, the topic, and a
 * replay that nobody holds; the update service answers beside it. */
static void thermometer_and_status(void) {
    thermo_seen s;
    tpp_updates_status st;
    CHECK(thermo_host_configure(R.thh, 500u, R.now) == TPP_LINK_OK);
    until(configured);
    s = thermo_host_seen_get(R.thh);
    CHECK(s.configure_status == 0 && s.interval_ms == 500u);
    CHECK(thermo_host_configure(R.thh, 50u, R.now) == TPP_LINK_OK);
    until(configured);
    CHECK(thermo_host_seen_get(R.thh).configure_status ==
          TPP_LINK_STATUS_INVALID_ARGUMENT);
    memset(&st, 0, sizeof st);
    CHECK(tpp_updates_host_inspect(R.hs, 0u, &st) == 0 &&
          st.state == TPP_UPDATES_STATE_IDLE && st.slot_capacity >= IMAGE);
    for (uint32_t i = 0u; i < 3u; i++) {
        CHECK(thermo_publish(R.th, R.now) == TPP_LINK_OK);
    }
    until(published);
    CHECK(thermo_host_seen_get(R.thh).readings == 3u);
    CHECK(thermo_host_replay(R.thh, 10, R.now) == TPP_LINK_OK);
    until(replayed);
    s = thermo_host_seen_get(R.thh);
    CHECK(s.replay_status == 0 && s.items == 10u && s.ordered == 1u &&
          s.first == THERMO_BASE + 50 && s.last == THERMO_BASE + 59);
}

/* A table other than the hub's is refused, in either order: the numbers of the
 * updates-only run (10 names) against the combined table, with a clear INVALID_ARGUMENT
 * from the attach. */
static void other_table_refused(void) {
    static const tpp_link_hub_ops no_ops;
    static _Alignas(8) uint8_t svc_mem[16384], host_mem[16384];
    tpp_link_table old = link_table;
    tpp_link_hub hub;
    tpp_link_hub_node node;
    tpp_updates_service *svc = NULL;
    tpp_updates_host *hs = NULL;
    old.names_count = 10u, old.names_digest = 0xbe4b1e22u,
    old.schema_digest = 0xc1d5d4cfu;
    memset(&hub, 0, sizeof hub), memset(&node, 0, sizeof node);
    CHECK(tpp_link_hub_attach(&hub, &node, &old, &no_ops, 0u) ==
          TPP_LINK_OK); /* the hub holds the updates-only table first */
    CHECK(tpp_updates_attach(&hub, svc_mem, (uint32_t)sizeof svc_mem, R.s.u, 2u, &svc) ==
              TPP_UPDATES_E_INVALID_ARGUMENT &&
          svc == NULL);
    CHECK(tpp_updates_host_attach(&hub, host_mem, (uint32_t)sizeof host_mem, &hs) ==
              TPP_UPDATES_E_INVALID_ARGUMENT &&
          hs == NULL);
    memset(&hub, 0, sizeof hub), memset(&node, 0, sizeof node);
    CHECK(tpp_updates_host_attach(&hub, host_mem, (uint32_t)sizeof host_mem, &hs) ==
          TPP_UPDATES_OK); /* the combined table first */
    CHECK(tpp_link_hub_attach(&hub, &node, &old, &no_ops, 0u) ==
          TPP_LINK_E_INVALID_ARGUMENT);
}

/* A link with fewer channels than the table needs opens, the Thermometer on channels 1 to
 * 3 answers, and an Updates call on channel 4 says INVALID_ARGUMENT: the glue cannot see
 * the channels. */
static void fewer_channels(void) {
    tpp_updates_status st;
    ol_close(&R);
    R.channels = 4u;
    CHECK(ol_open(&R, IMAGE, 0, NULL) == 0 && ol_wait_open(&R, 5000u));
    CHECK(thermo_host_configure(R.thh, 500u, R.now) == TPP_LINK_OK);
    until(configured);
    CHECK(thermo_host_seen_get(R.thh).configure_status == 0);
    memset(&st, 0, sizeof st);
    CHECK(tpp_updates_host_inspect(R.hs, 0u, &st) == TPP_UPDATES_E_INVALID_ARGUMENT);
    R.channels = 0u;
}

/* The overlap: the replay is open when the first chunk of the image is written and ends
 * before the last one, and the update goes on to CONFIRMED. */
static void stream_during_upload(void) {
    thermo_seen s;
    tpp_updates_attempt rec;
    ol_close(&R);
    CHECK(ol_open(&R, IMAGE, 1, on_item) == 0);
    CHECK(ol_wait_open(&R, 5000u));
    seen_n = 0u;
    CHECK(thermo_host_replay(R.thh, (int32_t)ITEMS, R.now) == TPP_LINK_OK);
    rec = update();
    s = thermo_host_seen_get(R.thh);
    CHECK(rec.outcome == TPP_UPDATES_OUTCOME_CONFIRMED && rec.bytes_sent == IMAGE &&
          rec.segments == 1u && rec.resends == 0u && scen_running_new(&R.s));
    CHECK(s.replay_status == 0 && s.items == ITEMS && s.ordered == 1u && seen_n == ITEMS);
    for (uint32_t k = 1u; k <= ITEMS;
         k++) { /* while the image was downloading: some of it written, not all of it */
        CHECK(seen_state[k] == TPP_UPDATES_STATE_DOWNLOADING && seen_offset[k] > 0u &&
              seen_offset[k] < IMAGE);
        CHECK(k == 1u || seen_offset[k] >= seen_offset[k - 1u]);
    }
    CHECK(seen_offset[ITEMS] > seen_offset[1]);
    (void)printf("replay of %u items inside the upload: offsets at the items", ITEMS);
    for (uint32_t k = 1u; k <= ITEMS; k++) {
        (void)printf(" %u", seen_offset[k]);
    }
    (void)printf(
        " of %u; update %s\n", IMAGE,
        rec.outcome == TPP_UPDATES_OUTCOME_CONFIRMED ? "CONFIRMED" : "NOT CONFIRMED");
    no_refusals(&R.dev_conn, "device");
    no_refusals(&R.host_conn, "host");
    scen_invariants(&R.s, "one link");
}

/** Runs the scenarios of one Link shared by updates and other services; 0 when every
 * check passes. */
int main(void) {
    table_agrees();
    other_table_refused();
    thermometer_and_status();
    stream_during_upload();
    fewer_channels();
    ol_close(&R);
    (void)printf("onelink: %u checks failed, %u scenario checks failed\n",
                 (uint32_t)check_failures, scen_failures);
    return CHECK_RESULT("onelink_test") || scen_failures != 0u;
}
