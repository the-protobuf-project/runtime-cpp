// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/examples/plat.c The fake platform with its state in a file; see plat.h.
   The file is mapped, so a store of the program reaches it at once: the flash of the
   slots and of the store are the mapping, and the bootloader's state is committed after
   every call that changes it, in two copies with a number and a CRC (the older is
   written, so a kill inside a commit leaves the other whole). @ingroup updates_examples
 */
#include "plat.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define MAGIC 0x4B465055u /* "UPFK" */
#define COPY_AT                                                                        \
    2048u /* the second copy of the bootloader's state; the first is at 0; both are in \
             the first page */
#define PAGE 4096u

/* The bootloader's state as a file keeps it: the fields of fake_boot that a restart does
 * not lose. */
typedef struct meta {
    uint32_t magic, crc, seq, profile, region_bytes, next_reason;
    uint32_t running, phys[2], ota[2], pending, unconfirmed, boots;
    fake_image image[2];
} meta;

static plat *g_plat; /* the hooks and the boot table of the fake device have no user
                        pointer of ours: one platform per program */
static tpp_updates_boot_ops g_boot; /* the table of the fake boot, whose calls that change
                                       the state are followed by a commit */
static uint32_t g_seq;

/** Writes the version major.minor.revision.build into 8 bytes, as the fake bootloader
 * keeps it. */
void plat_version_bytes(const tpp_updates_version *v, uint8_t out[8]) {
    out[0] = v->major, out[1] = v->minor, out[2] = (uint8_t)v->revision,
    out[3] = (uint8_t)(v->revision >> 8);
    out[4] = (uint8_t)v->build, out[5] = (uint8_t)(v->build >> 8),
    out[6] = (uint8_t)(v->build >> 16), out[7] = (uint8_t)(v->build >> 24);
}

/** The CRC-32 of the meta block with its own crc field set to 0. */
static uint32_t sum(const meta *m) {
    meta c = *m;
    c.crc = 0u;
    return tpp_updates_crc32((const uint8_t *)&c, (uint32_t)sizeof c);
}

/* The state of the bootloader into the older copy: a kill inside this memcpy leaves a
 * copy whose CRC fails, and the other copy is the state before. */
static void commit(plat *p) {
    const fake_boot *b = &p->d.boot;
    meta m;
    memset(&m, 0, sizeof m);
    m.magic = MAGIC, m.seq = ++g_seq, m.profile = p->profile,
    m.region_bytes = p->region_bytes, m.next_reason = p->next_reason;
    m.running = b->running, m.pending = b->pending, m.unconfirmed = b->unconfirmed,
    m.boots = b->boots;
    memcpy(m.phys, b->phys, sizeof m.phys), memcpy(m.ota, b->ota, sizeof m.ota),
        memcpy(m.image, b->image, sizeof m.image);
    m.crc = sum(&m);
    memcpy(p->map + (m.seq % 2u == 0u ? 0u : COPY_AT), &m, sizeof m);
}

/* The newest valid copy: 1 and its content in *out, 0 for a page of zeros (a new file),
 * -1 for anything else. */
static int newest(const plat *p, meta *out) {
    int found = 0, zero = 1;
    for (uint32_t c = 0u; c < 2u; c++) {
        meta m;
        memcpy(&m, p->map + (size_t)c * COPY_AT, sizeof m);
        for (size_t i = 0; i < sizeof m; i++) {
            zero &= ((const uint8_t *)&m)[i] == 0u;
        }
        if (m.magic != MAGIC || m.crc != sum(&m) || m.profile != p->profile ||
            m.region_bytes != p->region_bytes) {
            continue;
        }
        if (!found || m.seq - out->seq < 0x80000000u) {
            *out = m, found = 1;
        }
    }
    return found ? 1 : zero ? 0 : -1;
}

/* A record of the core: the fake bootloader learns the image of the offer (a real one
 * reads the header of the image it boots), the program is told, and the state is
 * committed. */
static void on_record(void *user, const uint8_t cell[96]) {
    tpp_updates_record r;
    (void)user;
    if (tpp_updates_record_decode(cell, &r) != TPP_UPDATES_CELL_VALID || g_plat == NULL) {
        return;
    }
    if (r.state >= TPP_UPDATES_STATE_OFFERED && r.state <= TPP_UPDATES_STATE_SWITCHING) {
        fake_boot *b = &g_plat->d.boot;
        fake_image *im = &b->image[b->phys[1u - b->running]];
        im->size = r.size, memcpy(im->digest, r.image_digest, 32);
        im->tag = (uint32_t)r.image_digest[0] | ((uint32_t)r.image_digest[1] << 8) |
                  ((uint32_t)r.image_digest[2] << 16) |
                  ((uint32_t)r.image_digest[3] << 24);
        plat_version_bytes(&r.to_version, im->version);
        commit(g_plat);
    }
    if (g_plat->note != NULL) {
        g_plat->note(g_plat->note_user, r.attempt_id, r.state, r.offset, r.size);
    }
}

/** Boot mark, then the state is written to the file, so a restart of the program sees it.
 */
static int32_t mark_trial(void *u, uint8_t slot) {
    int32_t rc = g_boot.mark_trial(u, slot);
    return commit(g_plat), rc;
}
/** Boot confirm, then the state is written to the file. */
static int32_t confirm(void *u) {
    int32_t rc = g_boot.confirm(u);
    return commit(g_plat), rc;
}
/** Boot rollback, then the state is written to the file. */
static int32_t request_rollback(void *u) {
    int32_t rc = g_boot.request_rollback(u);
    return commit(g_plat), rc;
}
/** Boot cancel, then the state is written to the file. */
static int32_t cancel_trial(void *u) {
    int32_t rc = g_boot.cancel_trial(u);
    return commit(g_plat), rc;
}

/* The file is [the two copies, one page][slots][their dirty bytes][store flash][its dirty
 * bytes]; the flash of the fake device is the mapping. */
static int map_file(plat *p, const char *path) {
    const size_t s1 = p->d.slots.size, s2 = p->d.store_flash.size,
                 total = PAGE + 2u * s1 + 2u * s2;
    struct stat st;
    int fd = open(path, O_RDWR | O_CREAT, 0600);
    if (fd < 0 || fstat(fd, &st) != 0 ||
        (st.st_size != 0 && (size_t)st.st_size != total) ||
        (st.st_size == 0 && ftruncate(fd, (off_t)total) != 0)) {
        return (void)(fd >= 0 && close(fd)), -1;
    }
    p->map = (uint8_t *)mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    (void)close(fd);
    if (p->map == MAP_FAILED) {
        return p->map = NULL, -1;
    }
    p->map_bytes = total;
    free(p->d.slots.mem), free(p->d.slots.dirty), free(p->d.store_flash.mem),
        free(p->d.store_flash.dirty);
    p->d.slots.mem = p->map + PAGE, p->d.slots.dirty = p->d.slots.mem + s1,
    p->d.store_flash.mem = p->d.slots.dirty + s1,
    p->d.store_flash.dirty = p->d.store_flash.mem + s2;
    return 0;
}

/** Opens the platform from the state file at path, or makes a new device when it holds
 * none; 0, or -1. */
int plat_open(plat *p, const char *path, uint32_t region_bytes, uint32_t profile) {
    meta m;
    int have;
    memset(p, 0, sizeof *p);
    p->region_bytes = region_bytes, p->profile = profile,
    p->next_reason = TPP_UPDATES_RESET_POWER_ON;
    if (fake_dev_init(&p->d, profile, region_bytes, PLAT_ERASE, 2u, 2u) != 0 ||
        map_file(p, path) != 0) {
        return -1;
    }
    have = newest(p, &m);
    if (have < 0) {
        return -1;
    }
    p->d.hooks.on_record = on_record;
    g_plat = p, g_boot = p->d.boot.ops;
    p->d.boot.ops.mark_trial = mark_trial, p->d.boot.ops.confirm = confirm,
    p->d.boot.ops.request_rollback = request_rollback,
    p->d.boot.ops.cancel_trial = cancel_trial;
    if (have ==
        0) { /* a new file: erased flash, the old image running; nothing is durable before
                the first commit, so a kill before it starts again from here */
        static const uint8_t kOld[8] = {1, 0, 0, 0, 1, 0, 0, 0};
        memset(p->d.slots.mem, 0xFF, p->d.slots.size),
            memset(p->d.store_flash.mem, 0xFF, p->d.store_flash.size);
        for (uint32_t i = 0u; i < PLAT_OLD_SIZE; i++) {
            p->old_img[i] = (uint8_t)(i * 7u + 1u);
        }
        fake_dev_install(&p->d, 0u, p->old_img, PLAT_OLD_SIZE, kOld);
        fake_dev_start(&p->d);
    } else {
        fake_boot *b = &p->d.boot;
        b->running = m.running, b->pending = m.pending, b->unconfirmed = m.unconfirmed,
        b->boots = m.boots;
        memcpy(b->phys, m.phys, sizeof m.phys), memcpy(b->ota, m.ota, sizeof m.ota),
            memcpy(b->image, m.image, sizeof m.image);
        g_seq = m.seq;
        fake_dev_restart(&p->d, m.next_reason);
    }
    commit(p); /* the stop's reason is used up: a kill from here on is a power loss */
    return 0;
}

/** Commits the reason of the next start and syncs the state file; 0, or -1. */
int plat_save(plat *p) {
    p->next_reason =
        p->d.cut.dead ? TPP_UPDATES_RESET_SOFTWARE : TPP_UPDATES_RESET_POWER_ON;
    commit(p);
    return msync(p->map, p->map_bytes, MS_SYNC) == 0 ? 0 : -1;
}

/** Unmaps the state file and frees the flash. */
void plat_close(plat *p) {
    if (p->map != NULL) {
        p->d.slots.mem = p->d.slots.dirty = p->d.store_flash.mem =
            p->d.store_flash.dirty = NULL; /* the mapping is not the heap's */
        (void)munmap(p->map, p->map_bytes);
        p->map = NULL;
    }
    fake_dev_free(&p->d);
    g_plat = NULL;
}
