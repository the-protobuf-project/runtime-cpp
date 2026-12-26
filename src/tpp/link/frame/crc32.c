/**
 * @file crc32.c
 * Stub of the crc32 module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see crc32.h).
 */
#include "tpp/link/frame/crc32.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_crc32_update(uint32_t crc, const uint8_t *data, uint32_t len, uint32_t *out) {
    /* TODO(core): Continues a CRC over data in the style of zlib crc32(): start with crc = 0, pass each result back... */
    TPP_LINK_UNUSED(crc);
    TPP_LINK_UNUSED(data);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_crc32_packet(uint32_t first_nonce, uint32_t second_nonce, const uint8_t *packet, uint32_t len,
                              uint32_t *out) {
    /* TODO(core): The CRC of one packet with its 8-byte prefix (spec.md section 4.3): first_nonce then second_nonce as... */
    TPP_LINK_UNUSED(first_nonce);
    TPP_LINK_UNUSED(second_nonce);
    TPP_LINK_UNUSED(packet);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    return TPP_LINK_E_UNSUPPORTED;
}
