/* The fake platform with its state in a file; see plat.h. */
#include "plat.h"

#include <stdio.h>
#include <string.h>

#define MAGIC 0x4B465055u /* "UPFK" */

static plat *g_plat; /* the hook of the fake device has no user pointer of ours: one platform per program */

void plat_version_bytes(const tpp_updates_version *v, uint8_t out[8]) {
    out[0] = v->major, out[1] = v->minor, out[2] = (uint8_t)v->revision, out[3] = (uint8_t)(v->revision >> 8);
    out[4] = (uint8_t)v->build, out[5] = (uint8_t)(v->build >> 8), out[6] = (uint8_t)(v->build >> 16), out[7] = (uint8_t)(v->build >> 24);
}

/* A record of the core: the fake bootloader learns the image of the offer (a real one reads the header of the image it boots), and the program is told. */
static void on_record(void *user, const uint8_t cell[96]) {
    tpp_updates_record r;
    (void)user;
    if (tpp_updates_record_decode(cell, &r) != TPP_UPDATES_CELL_VALID || g_plat == NULL) return;
    if (r.state >= TPP_UPDATES_STATE_OFFERED && r.state <= TPP_UPDATES_STATE_SWITCHING) {
        fake_boot *b = &g_plat->d.boot;
        fake_image *im = &b->image[b->phys[1u - b->running]];
        im->size = r.size, memcpy(im->digest, r.image_digest, 32);
        im->tag = (uint32_t)r.image_digest[0] | ((uint32_t)r.image_digest[1] << 8) | ((uint32_t)r.image_digest[2] << 16) | ((uint32_t)r.image_digest[3] << 24);
        plat_version_bytes(&r.to_version, im->version);
    }
    if (g_plat->note != NULL) g_plat->note(g_plat->note_user, r.attempt_id, r.state, r.offset, r.size);
}

static int init(plat *p) {
    if (fake_dev_init(&p->d, p->profile, p->region_bytes, PLAT_ERASE, 2u, 2u) != 0) return -1;
    p->d.hooks.on_record = on_record;
    g_plat = p;
    return 0;
}

static int first(plat *p) {
    static const uint8_t kOld[8] = {1, 0, 0, 0, 1, 0, 0, 0};
    for (uint32_t i = 0u; i < PLAT_OLD_SIZE; i++) p->old_img[i] = (uint8_t)(i * 7u + 1u);
    fake_dev_install(&p->d, 0u, p->old_img, PLAT_OLD_SIZE, kOld);
    fake_dev_start(&p->d);
    return 0;
}

static int rw(FILE *f, void *buf, size_t n, int write) { return (write ? fwrite(buf, 1, n, f) : fread(buf, 1, n, f)) == n ? 0 : -1; }

/* The persistent part of the fakes, in one order for both directions. */
static int walk(plat *p, FILE *f, int write) {
    fake_boot *b = &p->d.boot;
    uint32_t head[4] = {MAGIC, p->profile, p->region_bytes, p->next_reason};
    int bad = rw(f, head, sizeof head, write);
    if (!write && (bad || head[0] != MAGIC || head[1] != p->profile || head[2] != p->region_bytes)) return -1;
    p->next_reason = head[3];
    bad |= rw(f, &b->running, sizeof b->running, write) | rw(f, b->phys, sizeof b->phys, write) | rw(f, b->ota, sizeof b->ota, write) | rw(f, &b->pending, sizeof b->pending, write);
    bad |= rw(f, &b->unconfirmed, sizeof b->unconfirmed, write) | rw(f, &b->boots, sizeof b->boots, write) | rw(f, b->image, sizeof b->image, write);
    bad |= rw(f, p->d.slots.mem, p->d.slots.size, write) | rw(f, p->d.slots.dirty, p->d.slots.size, write);
    bad |= rw(f, p->d.store_flash.mem, p->d.store_flash.size, write) | rw(f, p->d.store_flash.dirty, p->d.store_flash.size, write);
    return bad ? -1 : 0;
}

int plat_open(plat *p, const char *path, uint32_t region_bytes, uint32_t profile) {
    FILE *f = fopen(path, "rb");
    memset(p, 0, sizeof *p);
    p->region_bytes = region_bytes, p->profile = profile, p->next_reason = TPP_UPDATES_RESET_POWER_ON;
    if (init(p) != 0) return -1;
    if (f == NULL) return first(p);
    if (walk(p, f, 0) != 0) return (void)fclose(f), -1;
    (void)fclose(f);
    fake_dev_restart(&p->d, p->next_reason);
    return 0;
}

int plat_save(plat *p, const char *path) {
    FILE *f = fopen(path, "wb");
    int rc;
    if (f == NULL) return -1;
    p->next_reason = p->d.cut.dead ? TPP_UPDATES_RESET_SOFTWARE : TPP_UPDATES_RESET_POWER_ON;
    rc = walk(p, f, 1);
    return fclose(f) == 0 ? rc : -1;
}

void plat_close(plat *p) {
    fake_dev_free(&p->d);
    g_plat = NULL;
}
