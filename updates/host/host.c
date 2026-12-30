// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/host/host.c The host: attach before the link exists, use after connect,
 * the wait that steps the link through the io, and the two topics. @ingroup updates_host
 */
#include <string.h>

#include "hostp.h" /* before codecs.inc: the codecs use the names of the generated header */
#include "codecs.inc"

uint32_t tpp_updates_host_size(void) {
    return (uint32_t)((sizeof(tpp_updates_host) + (TPP_UPDATES_ALIGN - 1u)) &
                      ~(size_t)(TPP_UPDATES_ALIGN - 1u));
}

int32_t tpp_updates_host_attach(struct tpp_link_hub *hub, void *memory,
                                uint32_t memory_len, tpp_updates_host **out) {
    int32_t rc;
    if (hub == NULL || memory == NULL || out == NULL ||
        memory_len < tpp_updates_host_size() ||
        ((uintptr_t)memory & (TPP_UPDATES_ALIGN - 1u)) != 0u) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    memset(memory, 0, tpp_updates_host_size());
    rc = updates_link_attach(hub, &((tpp_updates_host *)memory)->svc);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    *out = (tpp_updates_host *)memory;
    return TPP_UPDATES_OK;
}

/** PublishUpdateProgress arrived: counts it and keeps its offset. @param user the host
 * @param m the message @param now_ms the clock @return TPP_LINK_OK */
static int32_t on_progress(void *user,
                           const tpp_updates_v1_PublishUpdateProgressRequest *m,
                           uint64_t now_ms) {
    tpp_updates_host *h = (tpp_updates_host *)user;
    (void)now_ms;
    h->notes.progress++;
    h->notes.progress_offset = (uint32_t)m->offset;
    return TPP_LINK_OK;
}

/** PublishUpdateEvent arrived: counts it and keeps its attempt, state and reason.
 * @param user the host @param m the message @param now_ms the clock @return TPP_LINK_OK
 */
static int32_t on_event(void *user, const tpp_updates_v1_PublishUpdateEventRequest *m,
                        uint64_t now_ms) {
    tpp_updates_host *h = (tpp_updates_host *)user;
    (void)now_ms;
    h->notes.events++;
    h->notes.event_attempt = (uint32_t)m->attempt_id,
    h->notes.event_state = (uint32_t)m->state,
    h->notes.event_reason = (uint32_t)m->reason;
    return TPP_LINK_OK;
}

int32_t tpp_updates_host_use(tpp_updates_host *h, struct tpp_link *link,
                             const tpp_updates_host_io *io) {
    int32_t rc;
    if (h == NULL || link == NULL || io == NULL || io->step == NULL || h->used) {
        return TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    rc = updates_link_use(&h->svc, link, &g_codecs);
    if (rc == TPP_LINK_OK) {
        rc = updates_link_on_publish_update_progress(&h->svc, on_progress, h);
    }
    if (rc == TPP_LINK_OK) {
        rc = updates_link_on_publish_update_event(&h->svc, on_event, h);
    }
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    h->link = link, h->io = *io, h->used = 1u;
    return io->step(
        io->user,
        &h->now); /* the first step takes the clock: every wait is a time from now */
}

tpp_updates_host_notes tpp_updates_host_notes_get(const tpp_updates_host *h) {
    return h->notes;
}

uint64_t tpp_updates_host_now(const tpp_updates_host *h) {
    return h->now;
}

int32_t host_wait(tpp_updates_host *h, const uint32_t *done, uint32_t deadline_ms) {
    const uint64_t end =
        h->now + deadline_ms + 1000u; /* Link's own deadline answers first: this bound
                                         only ends a loop that nothing answers */
    while (!*done) {
        int32_t rc = h->io.step(h->io.user, &h->now);
        if (rc != TPP_UPDATES_OK) {
            return rc;
        }
        if (h->now > end) {
            return TPP_UPDATES_HOST_DEADLINE_EXCEEDED;
        }
    }
    return TPP_UPDATES_OK;
}

int32_t host_finish(tpp_updates_host *h, int32_t rc, uint32_t deadline_ms) {
    if (rc != TPP_LINK_OK) {
        return rc < 0 ? rc : TPP_UPDATES_E_INVALID_ARGUMENT;
    }
    rc = host_wait(h, &h->p.done, deadline_ms);
    return rc != TPP_UPDATES_OK ? rc : h->p.status;
}

void host_version_read(tpp_updates_version *out, const tpp_updates_v1_Version *v) {
    out->major = (uint8_t)v->major, out->minor = (uint8_t)v->minor,
    out->revision = (uint16_t)v->revision, out->build = (uint32_t)v->build;
}

void host_record_of(tpp_updates_record *r, const tpp_updates_v1_AttemptStatus *a) {
    memset(r, 0, sizeof *r);
    r->attempt_id = (uint32_t)a->attempt_id, r->state = (uint8_t)a->state,
    r->reason = (uint8_t)a->reason, r->offset = (uint32_t)a->offset,
    r->size = (uint32_t)a->size;
    host_version_read(&r->from_version, &a->previous_version);
    host_version_read(&r->to_version, &a->target_version);
    memcpy(r->image_digest, a->image_digest.bytes,
           a->image_digest.size < 32u ? a->image_digest.size : 32u);
    r->security_version = (uint32_t)a->security_version,
    r->flags = (uint32_t)a->reset_reason & TPP_UPDATES_FLAG_RESET_MASK;
}
