// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/scen/host.c The updater of the scenarios: what tracking.md section
 * 4 says it does, one step at a time so that a cancel or a cut can land between any two.
 * @ingroup updates_tests */
#include <string.h>

#include "updates/tests/scen/scen.h"

/* Sends the image from the device's offset until the staging is full, the image is in, or
 * the session is "lost" (drop_every chunks): one call of UploadImage. */
static int upload_call(scen *s, uint32_t chunk) {
    tpp_updates_reply rp;
    uint32_t sent = 0u, off;
    int32_t rc = tpp_updates_upload_open(s->u, s->attempt, &rp);
    if (rc != 0 || rp.decision != TPP_UPDATES_DECISION_ACCEPTED) {
        return 0;
    }
    off = rp.offset;
    for (uint32_t guard = 0u; off < s->new_size && guard < 100000u && !s->d.cut.dead;
         guard++) {
        const uint32_t n = s->new_size - off < chunk ? s->new_size - off : chunk;
        uint8_t buf[240];
        memcpy(buf, s->new_img + off, n);
        if (s->corrupt && off <= s->new_size / 2u && off + n > s->new_size / 2u) {
            buf[s->new_size / 2u - off] ^=
                0x40u; /* what is sent differs from the manifest */
        }
        rc = tpp_updates_upload(s->u, s->attempt, off, buf, n);
        if (rc == TPP_UPDATES_E_WOULD_BLOCK) {
            scen_step(s); /* the core writes one staged chunk */
            continue;
        }
        if (rc != 0) {
            return 0;
        }
        off += n;
        sent++;
        if (s->cancel_at == TPP_UPDATES_STATE_DOWNLOADING && sent == 3u) {
            return tpp_updates_cancel(s->u, s->attempt) == 0;
        }
        if (s->drop_every != 0u && sent % s->drop_every == 0u) {
            break; /* the session is lost: what is staged is still written */
        }
    }
    return 1;
}

/** The new image runs as a trial: the scenario resets it once when it asks to, else
 * confirms it. */
static void in_trial(scen *s) {
    if (s->reset_in_trial && !s->reset_done) {
        s->reset_done = 1u;
        scen_restart(s, TPP_UPDATES_RESET_WATCHDOG, 0);
        return;
    }
    if (!s->no_confirm) {
        tpp_updates_confirm_trial(s->u, s->attempt);
    }
    scen_step(s);
}

/** Acts as the updater until the attempt ends, the power is cut or an offer is refused,
 * restarting the device when the core asks; the SCEN_ result. */
uint32_t scen_host(scen *s) {
    while (s->steps++ < SCEN_MAX_STEPS) {
        tpp_updates_status st;
        tpp_updates_reply rp;
        if (s->d.cut.fired && s->d.cut.dead) {
            return SCEN_CUT;
        }
        if (s->d.cut.dead) { /* a restart that the core asked for, not a cut: bounded, so
                                that a device that restarts for ever fails the run
                                (invariant I10) */
            if (++s->asked > SCEN_MAX_ASKED) {
                return SCEN_STUCK;
            }
            scen_restart(s, TPP_UPDATES_RESET_SOFTWARE, 0);
            continue;
        }
        st = scen_status(s);
        if (st.security_floor > s->floor_seen) {
            s->floor_seen = st.security_floor;
        }
        if (st.state == s->cancel_at && st.state != TPP_UPDATES_STATE_DOWNLOADING &&
            st.attempt_id == s->attempt) {
            SCEN_CHECK(tpp_updates_cancel(s->u, s->attempt) == 0 || s->d.cut.dead);
            continue;
        }
        if (st.attempt_id == s->attempt && (st.state == TPP_UPDATES_STATE_CONFIRMED ||
                                            st.state == TPP_UPDATES_STATE_ROLLED_BACK ||
                                            st.state == TPP_UPDATES_STATE_FAILED)) {
            for (uint32_t j = 0u; j < 3u && !s->d.cut.dead; j++) {
                scen_step(s); /* a rollback restarts the device: let it, so that the old
                                 image runs when the run ends */
            }
            if (s->d.cut.dead && !s->d.cut.fired) {
                scen_restart(s, TPP_UPDATES_RESET_SOFTWARE, 0);
            }
            return s->d.cut.fired && s->d.cut.dead ? SCEN_CUT : SCEN_ENDED;
        }
        switch (st.state) {
            case TPP_UPDATES_STATE_OFFERED:
            case TPP_UPDATES_STATE_DOWNLOADING:
                if (!upload_call(s, st.max_chunk)) {
                    scen_step(s);
                    if (s->d.cut.dead) {
                        break;
                    }
                    if (tpp_updates_status_get(s->u, &st) == 0 &&
                        st.state == TPP_UPDATES_STATE_FAILED) {
                        break;
                    }
                }
                while (tpp_updates_credit(s->u) < 2u && !s->d.cut.dead && scen_step(s)) {
                } /* drain what is staged */
                scen_step(s); /* and the end of the image: sync, finish, VERIFYING */
                break;
            case TPP_UPDATES_STATE_VERIFYING:
                scen_step(s);
                break;
            case TPP_UPDATES_STATE_READY:
                if (s->stop_ready) {
                    return SCEN_READY;
                }
                if (tpp_updates_apply(s->u, s->attempt, 0u, &rp) == 0 &&
                    rp.decision == TPP_UPDATES_DECISION_REFUSED) {
                    s->refused = rp.reason;
                    if (rp.reason != TPP_UPDATES_REASON_BUSY &&
                        rp.reason != TPP_UPDATES_REASON_BATTERY_LOW) {
                        break; /* an end state: the loop sees it */
                    }
                }
                if (s->cut_after != 0u && !s->cut_done &&
                    s->readback_polls + 1u ==
                        s->cut_after) { /* a cut in the read-back: RAM is lost, nothing
                                           durable was written yet */
                    s->cut_done = 1u;
                    SCEN_CHECK(scen_restart(s, TPP_UPDATES_RESET_POWER_ON, 0) == 0);
                    SCEN_CHECK(scen_status(s).state ==
                               TPP_UPDATES_STATE_READY); /* the attempt is READY again and
                                                            a new apply starts the
                                                            read-back from its start */
                    scen_invariants(s, "read-back cut");
                    s->readback_polls = 0u;
                    break;
                }
                s->readback_polls++;
                scen_step(s);
                break;
            case TPP_UPDATES_STATE_SWITCHING:
                scen_step(s);
                break;
            case TPP_UPDATES_STATE_TRIAL:
                in_trial(s);
                break;
            default: /* none, or the end of an attempt that is not this one: offer */
                if (tpp_updates_offer(s->u, s->attempt, s->body, 108u, FAKE_KEY_ID,
                                      s->sig, 64u, 0u, &rp) == 0 &&
                    rp.decision == TPP_UPDATES_DECISION_REFUSED) {
                    s->refused = rp.reason;
                    return SCEN_REFUSED;
                }
        }
    }
    return SCEN_STUCK;
}
