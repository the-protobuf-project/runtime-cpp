// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_send.h
 * The send calls of streaming (spec.md sections 6.7 and 7.7), internal to the core: the
 * ITEM, END and RITEM of the application and its consume, implemented in strm_send.c.
 * With TPP_LINK_STREAMING 0 each is an inline stand-in that answers UNSUPPORTED. Included
 * by strm.h.
 * @ingroup link_stream */
#ifndef TPP_LINK_CORE_STRM_SEND_H_
#define TPP_LINK_CORE_STRM_SEND_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/options.h"

#ifdef __cplusplus
extern "C" {
#endif

#if TPP_LINK_STREAMING

/** An ITEM of the request stream of an issued call, the first of the send calls of the
 * application (spec.md sections 6.7 and 7.7): their local results are in the order
 * of 6.7. @param l the link @param call_id the id of the call @param payload the item
 * @param len the bytes of payload @return TPP_LINK_OK, or an error code in the order of
 * spec.md section 6.7 */
int32_t tpp_link_strm_item(tpp_link *l, uint32_t call_id, const uint8_t *payload,
                           uint32_t len);
/** An END of the request stream of an issued call. @param l the link @param call_id the
 * id of the call @return TPP_LINK_OK, or an error code in the order of spec.md
 * section 6.7 */
int32_t tpp_link_strm_end(tpp_link *l, uint32_t call_id);
/** An RITEM of the reply stream of a served call. @param l the link @param call_id the id
 * of the call @param payload the item @param len the bytes of payload @return
 * TPP_LINK_OK, or an error code in the order of spec.md section 6.7 */
int32_t tpp_link_strm_ritem(tpp_link *l, uint32_t call_id, const uint8_t *payload,
                            uint32_t len);
/** consume(call, n) of the caller (side 0) or the callee (side 1): spec.md section 7.7,
 * rule 2. @param l the link @param side 0 for the caller, 1 for the callee @param call_id
 * the id of the call @param n the items consumed @return TPP_LINK_OK, or an error code */
int32_t tpp_link_strm_consume(tpp_link *l, uint32_t side, uint32_t call_id, uint32_t n);

#else

/** Built out: UNSUPPORTED. @param l the link @param call_id the id of the call
 * @param payload the item @param len the bytes of payload @return UNSUPPORTED */
static inline int32_t tpp_link_strm_item(tpp_link *l, uint32_t call_id,
                                         const uint8_t *payload, uint32_t len) {
    (void)l;
    (void)call_id;
    (void)payload;
    (void)len;
    return TPP_LINK_E_UNSUPPORTED;
}
/** Built out: UNSUPPORTED. @param l the link @param call_id the id of the call @return
 * UNSUPPORTED */
static inline int32_t tpp_link_strm_end(tpp_link *l, uint32_t call_id) {
    (void)l;
    (void)call_id;
    return TPP_LINK_E_UNSUPPORTED;
}
/** Built out: UNSUPPORTED. @param l the link @param call_id the id of the call
 * @param payload the item @param len the bytes of payload @return UNSUPPORTED */
static inline int32_t tpp_link_strm_ritem(tpp_link *l, uint32_t call_id,
                                          const uint8_t *payload, uint32_t len) {
    (void)l;
    (void)call_id;
    (void)payload;
    (void)len;
    return TPP_LINK_E_UNSUPPORTED;
}
/** Built out: UNSUPPORTED. @param l the link @param side 0 for the caller, 1 for the
 * callee @param call_id the id of the call @param n the items consumed @return
 * UNSUPPORTED */
static inline int32_t tpp_link_strm_consume(tpp_link *l, uint32_t side, uint32_t call_id,
                                            uint32_t n) {
    (void)l;
    (void)side;
    (void)call_id;
    (void)n;
    return TPP_LINK_E_UNSUPPORTED;
}

#endif

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_STRM_SEND_H_ */
