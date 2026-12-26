/**
 * @file api_strm.c
 * Public entry points of streaming calls (spec.md section 7.7): send an item, end the request stream, send an RITEM, consume. The handle and the due
 * timers are handled here (api.md section 4, rule 5); the work is strm_send.c. With TPP_LINK_STREAMING 0 the functions of strm.h answer UNSUPPORTED.
 * These may be called from inside a callback: they only queue.
 */
#include "tpp/link.h"
#include "tpp/link/core/api.h"
#include "tpp/link/core/strm.h"

int32_t tpp_link_send_item(tpp_link *l, uint32_t call_id, const uint8_t *payload, uint32_t len, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 1u);
    return rc != TPP_LINK_OK ? rc : tpp_link_strm_item(l, call_id, payload, len);
}

int32_t tpp_link_end(tpp_link *l, uint32_t call_id, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 1u);
    return rc != TPP_LINK_OK ? rc : tpp_link_strm_end(l, call_id);
}

int32_t tpp_link_send_ritem(tpp_link *l, uint32_t call_id, const uint8_t *payload, uint32_t len, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 1u);
    return rc != TPP_LINK_OK ? rc : tpp_link_strm_ritem(l, call_id, payload, len);
}

int32_t tpp_link_consume(tpp_link *l, uint32_t side, uint32_t call_id, uint32_t n, uint64_t now_ms) {
    int32_t rc = tpp_link_api_enter(l, now_ms, 1u);
    return rc != TPP_LINK_OK ? rc : tpp_link_strm_consume(l, side, call_id, n);
}
