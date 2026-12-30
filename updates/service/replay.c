// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/service/replay.c ReplayUpdateAttempts, the server stream of the history
 * (newest first, one attempt in each item, one replay at a time), and the two topics
 * (service.md section 1). @ingroup updates_service */
#include <string.h>

#include "svc.h"

/** Sends the next items until the caller has no room (WOULD_BLOCK: the ready step goes
 * on), then ends the call with OK. NOT_FOUND is the end of the call. @param s the glue
 * @param now_ms the clock */
static void pump(tpp_updates_service *s, uint64_t now_ms) {
    int32_t rc = TPP_LINK_OK;
    while (s->rp_at < s->rp_end) {
        tpp_updates_v1_ReplayUpdateAttemptsResponse item;
        tpp_updates_record r;
        if (tpp_updates_history_get(s->core, s->rp_at, &r) != TPP_UPDATES_OK) {
            s->rp_end = s->rp_at; /* the history holds fewer than asked for */
            break;
        }
        memset(&item, 0, sizeof item);
        item.has_attempt = true;
        svc_attempt(&item.attempt, &r, r.offset);
        rc = updates_link_send_replay_update_attempts(&s->rp_cx, &item, now_ms);
        if (rc != TPP_LINK_OK) {
            break;
        }
        s->rp_at++;
    }
    if (rc == TPP_LINK_OK) {
        rc = updates_link_finish_replay_update_attempts(&s->rp_cx, now_ms);
    }
    if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_BUSY) {
        return;
    }
    if (rc != TPP_LINK_OK && rc != TPP_LINK_E_NOT_FOUND) {
        (void)updates_link_fail_replay_update_attempts(&s->rp_cx,
                                                       TPP_LINK_STATUS_INTERNAL, now_ms);
    }
    s->rp_active = 0u;
}

/** ReplayUpdateAttempts starts: InvalidArgument for a count outside 1 to 1000, Busy while
 * a replay runs, else the first records go out. @param user the glue @param cx the call
 * @param req the request @param now_ms the clock @return TPP_LINK_OK, or TPP_LINK_E_BUSY
 * to be called again */
static int32_t on_start(void *user, const updates_link_call_ctx *cx,
                        const tpp_updates_v1_ReplayUpdateAttemptsRequest *req,
                        uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    if (req->max_count < 1 || req->max_count > 1000) {
        return updates_link_fail_replay_update_attempts(
                   cx, TPP_LINK_STATUS_INVALID_ARGUMENT, now_ms) == TPP_LINK_OK
                   ? TPP_LINK_OK
                   : TPP_LINK_E_BUSY;
    }
    if (s->rp_active) {
        return TPP_LINK_E_BUSY; /* one replay at a time: the updater sends the REQUEST
                                   again */
    }
    s->rp_cx = *cx, s->rp_at = 0u, s->rp_end = (uint32_t)req->max_count,
    s->rp_active = 1u;
    pump(s, now_ms);
    return TPP_LINK_OK;
}

/** ReplayUpdateAttempts failed on the link: ends the call with its status (Internal for
 * none) and frees the replay. @param user the glue @param cx the call @param status its
 * status @param now_ms the clock */
static void on_failed(void *user, const updates_link_call_ctx *cx, int32_t status,
                      uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    (void)updates_link_fail_replay_update_attempts(
        cx, status == 0 ? TPP_LINK_STATUS_INTERNAL : status, now_ms);
    s->rp_active = 0u;
}

/** Cancelled, deadline passed or session lost: free the state, or every later replay is
 * BUSY. @param user the glue @param cx the call @param status its status @param now_ms
 * the clock */
static void on_ended(void *user, const updates_link_call_ctx *cx, int32_t status,
                     uint64_t now_ms) {
    (void)cx, (void)status, (void)now_ms;
    ((tpp_updates_service *)user)->rp_active = 0u;
}

/** The stream has room again: sends the next records. @param user the glue @param cx the
 * call @param now_ms the clock */
static void on_ready(void *user, const updates_link_call_ctx *cx, uint64_t now_ms) {
    tpp_updates_service *s = (tpp_updates_service *)user;
    (void)cx;
    if (s->rp_active) {
        pump(s, now_ms);
    }
}

/** The steps of ReplayUpdateAttempts that the glue serves. */
static const updates_link_replay_update_attempts_steps g_replay_steps = {
    .start = on_start, .failed = on_failed, .ended = on_ended, .ready = on_ready};

int32_t svc_streams_serve(tpp_updates_service *s) {
    const int32_t rc = svc_streams_serve_upload(s);
    return rc == TPP_LINK_OK
               ? updates_link_serve_replay_update_attempts(&s->svc, &g_replay_steps, s)
               : rc;
}

/* An event for a state that the updater should not miss; progress while the image comes
 * in and is checked, at most once a second. */
void svc_publish(tpp_updates_service *s, uint64_t now_ms) {
    tpp_updates_status st;
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    (void)tpp_updates_status_get(s->core, &st);
    if ((st.state != s->pub_state || st.reason != s->pub_reason) &&
        st.state >= TPP_UPDATES_STATE_READY && st.state != TPP_UPDATES_STATE_SWITCHING) {
        tpp_updates_v1_PublishUpdateEventRequest ev;
        memset(&ev, 0, sizeof ev);
        ev.attempt_id = (int32_t)st.attempt_id,
        ev.state = (tpp_updates_v1_UpdateState)st.state,
        ev.reason = (tpp_updates_v1_UpdateReason)st.reason, ev.has_running_version = true;
        svc_version(&ev.running_version, &st.running);
        if (updates_link_publish_update_event(&s->svc, &ev, now_ms) ==
            TPP_LINK_E_WOULD_BLOCK) {
            return; /* the next turn tries again */
        }
    }
    s->pub_state = st.state, s->pub_reason = st.reason;
    if ((st.state == TPP_UPDATES_STATE_DOWNLOADING ||
         st.state == TPP_UPDATES_STATE_VERIFYING) &&
        st.offset != s->pub_offset && now_ms >= s->pub_ms + 1000u) {
        tpp_updates_v1_PublishUpdateProgressRequest pr;
        memset(&pr, 0, sizeof pr);
        pr.attempt_id = (int32_t)st.attempt_id,
        pr.state = (tpp_updates_v1_UpdateState)st.state, pr.offset = st.offset,
        pr.size = st.size;
        if (updates_link_publish_update_progress(&s->svc, &pr, now_ms) !=
            TPP_LINK_E_WOULD_BLOCK) {
            s->pub_offset = st.offset, s->pub_ms = now_ms; /* best effort */
        }
    }
}
