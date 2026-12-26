/* The factories of the memory driver; see connect.h. */
#include "link/drivers/memory/connect.h"

#include <string.h>

#include "link/drivers/shared/nonce.h"

/* What the slot holds: the wire and the end. */
typedef struct memory_state {
    tpp_host_pair *pair;
    uint32_t end;
} memory_state;

TPP_LINK_STATIC_ASSERT(sizeof(memory_state) <= TPP_LINK_CONN_SLOT_BYTES, "the state of the memory driver fits the slot of a conn");

/* The defaults: what NULL options mean. */
static const tpp_link_memory_options kDefaults = {sizeof(tpp_link_memory_options), TPP_LINK_ABI_VERSION, NULL};

/* Close the end in the slot (the close of a conn that owns it). */
static void close_slot(void *state) {
    const memory_state *s = (const memory_state *)state;
    tpp_host_pair_close(s->pair, s->end);
}

int32_t tpp_link_memory_attach(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, int owned) {
    tpp_link_transport_ops ops;
    int32_t rc = (conn == NULL || pair == NULL) ? TPP_LINK_E_INVALID_ARGUMENT : tpp_host_pair_ops(pair, end, &ops);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    memory_state *s = (memory_state *)(void *)conn->slot.bytes;
    s->pair = pair;
    s->end = end;
    tpp_link_conn_bind(conn, &ops, close_slot, owned);
    return TPP_LINK_OK;
}

/* Both factories: the facts of the end, begin, attach, finish. */
static int32_t make(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, int owned, const tpp_link_memory_options *options,
                    const tpp_link_config *config, void *memory, uint32_t memory_len) {
    const tpp_link_memory_options *o = options != NULL ? options : &kDefaults;
    tpp_link_transport_ops ops;
    uint32_t lacking = 0u;
    if (o->struct_size >= sizeof *o && o->missing != NULL) {
        *o->missing = 0u;
    }
    int32_t rc = o->struct_size < sizeof *o ? TPP_LINK_E_ABI_MISMATCH
                 : (pair == NULL || conn == NULL)  ? TPP_LINK_E_INVALID_ARGUMENT
                                                    : tpp_host_pair_ops(pair, end, &ops);
    if (rc != TPP_LINK_OK) {
        if (conn != NULL) {
            memset(conn, 0, sizeof *conn);
        }
        return rc;
    }
    rc = tpp_link_conn_begin(conn, config, ops.mtu, ops.flags, tpp_host_nonce, &lacking, memory, memory_len);
    if (rc != TPP_LINK_OK) {
        if (o->missing != NULL) {
            *o->missing = lacking;
        }
        return rc;
    }
    rc = tpp_link_memory_attach(conn, pair, end, owned);
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, o->missing, 0u, NULL, 0) : tpp_link_conn_finish(conn);
}

int32_t tpp_link_memory_connect(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, const tpp_link_memory_options *options, const tpp_link_config *config,
                                void *memory, uint32_t memory_len) {
    return make(conn, pair, end, 1, options, config, memory, memory_len);
}

int32_t tpp_link_memory_use(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, const tpp_link_memory_options *options, const tpp_link_config *config,
                            void *memory, uint32_t memory_len) {
    return make(conn, pair, end, 0, options, config, memory, memory_len);
}
