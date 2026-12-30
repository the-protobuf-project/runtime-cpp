// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link_typed.h
 * Typed helpers for C (api.md section 2.1): static inline functions over tpp/link.h that
 * encode a message into caller scratch and make the plain call. Optional; not part of the
 * core or its ABI; the core never includes it.
 * @ingroup link_abi */
#ifndef TPP_LINK_TYPED_H
#define TPP_LINK_TYPED_H

#include <stddef.h>
#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A codec for one message type. Initialise with designated initialisers in the order
 * .encode, .decode, .max_size. */
typedef struct tpp_link_codec {
    /// TPP_LINK_OK or a negative code
    int32_t (*encode)(const void *msg, uint8_t *out, uint32_t cap, uint32_t *len);
    /// TPP_LINK_OK or a negative code
    int32_t (*decode)(const uint8_t *in, uint32_t len, void *msg);
    /// largest encoded size in bytes
    uint32_t max_size;
    /// zero
    uint32_t reserved;
} tpp_link_codec;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_codec) == 24, "codec is 24 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_codec) == 16, "codec is 16 bytes on 32 bits");
#endif

/** Encode msg into scratch (at least codec->max_size bytes, else BUFFER_TOO_SMALL), then
 * tpp_link_publish. No result callback. @param l the link @param channel the channel
 * @param id the message's id @param flags the publish flags @param codec the codec of msg
 * @param msg the message @param scratch the buffer of the encoding @param scratch_cap its
 * bytes @param now_ms the time now, in ms @return TPP_LINK_OK, or an error code of the
 * codec or of tpp_link_publish */
static inline int32_t tpp_link_publish_msg(tpp_link *l, uint32_t channel, uint32_t id,
                                           uint32_t flags, const tpp_link_codec *codec,
                                           const void *msg, uint8_t *scratch,
                                           uint32_t scratch_cap, uint64_t now_ms) {
    uint32_t len = 0;
    int32_t rc;
    if (codec == NULL || codec->encode == NULL || scratch == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (scratch_cap < codec->max_size) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    rc = codec->encode(msg, scratch, scratch_cap, &len);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (len > scratch_cap) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    {
        const tpp_link_publish_args a = {TPP_LINK_HEAD(tpp_link_publish_args),
                                         .payload = scratch,
                                         .user = NULL,
                                         .on_result = NULL,
                                         .channel = channel,
                                         .id = id,
                                         .flags = flags,
                                         .payload_len = len};
        return tpp_link_publish(l, &a, now_ms);
    }
}

/** Encode req into scratch, then tpp_link_call; *call_id receives the id of the call.
 * @param l the link @param channel the channel @param id the method's id
 * @param deadline_ms the deadline of the call, in ms @param codec the codec of req
 * @param req the request @param scratch the buffer of the encoding @param scratch_cap its
 * bytes
 * @param on_result the result callback @param user passed to on_result @param call_id
 * receives the id of the call @param now_ms the time now, in ms @return TPP_LINK_OK, or
 * an error code of the codec or of tpp_link_call */
static inline int32_t tpp_link_call_msg(
    tpp_link *l, uint32_t channel, uint32_t id, uint32_t deadline_ms,
    const tpp_link_codec *codec, const void *req, uint8_t *scratch, uint32_t scratch_cap,
    void (*on_result)(void *user, const tpp_link_result *r), void *user,
    uint32_t *call_id, uint64_t now_ms) {
    uint32_t len = 0;
    int32_t rc;
    if (codec == NULL || codec->encode == NULL || scratch == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (scratch_cap < codec->max_size) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    rc = codec->encode(req, scratch, scratch_cap, &len);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (len > scratch_cap) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    {
        const tpp_link_call_args a = {TPP_LINK_HEAD(tpp_link_call_args),
                                      .payload = scratch,
                                      .user = user,
                                      .on_result = on_result,
                                      .channel = channel,
                                      .id = id,
                                      .deadline_ms = deadline_ms,
                                      .payload_len = len};
        return tpp_link_call(l, &a, call_id, now_ms);
    }
}

/** Answer a served call; rep NULL means an empty payload and then codec may be NULL.
 * @param l the link @param call_id the id of the served call @param status the status of
 * the answer @param codec the codec of rep @param rep the answer, or NULL @param scratch
 * the buffer of the encoding @param scratch_cap its bytes @param now_ms the time now, in
 * ms @return TPP_LINK_OK, or an error code of the codec or of tpp_link_reply */
static inline int32_t tpp_link_reply_msg(tpp_link *l, uint32_t call_id, int32_t status,
                                         const tpp_link_codec *codec, const void *rep,
                                         uint8_t *scratch, uint32_t scratch_cap,
                                         uint64_t now_ms) {
    uint32_t len = 0;
    int32_t rc;
    if (rep == NULL) {
        return tpp_link_reply(l, call_id, status, NULL, 0, now_ms);
    }
    if (codec == NULL || codec->encode == NULL || scratch == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (scratch_cap < codec->max_size) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    rc = codec->encode(rep, scratch, scratch_cap, &len);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (len > scratch_cap) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    return tpp_link_reply(l, call_id, status, scratch, len, now_ms);
}

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_TYPED_H */
