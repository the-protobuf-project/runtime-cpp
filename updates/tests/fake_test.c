// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/fake_test.c The fake platform: the three boot profiles through a
   whole trial (new image, reset, confirm, revert), the slot's sequential writes and
   strict rules, the hooks and the clock, and the power cut at a boot call. The device
   core is not here; the test drives the platform tables as the core will.
   @ingroup updates_tests */
#include <string.h>

#include "updates/tests/check.h"
#include "updates/tests/fake/dev.h"

static const uint8_t kV1[8] = {1, 0, 0, 0, 1, 0, 0, 0}, kV2[8] = {1, 0, 0, 0, 2, 0, 0, 0};

/** n bytes of an image that starts at seed. */
static void image(uint8_t *p, uint32_t n, uint8_t seed) {
    for (uint32_t i = 0u; i < n; i++) {
        p[i] = (uint8_t)(seed + i * 31u);
    }
}

/* Writes the new image through the slot table in chunks of 192, as the core will, and
 * finishes it. */
static void download(fake_dev *d, const uint8_t *img, uint32_t size) {
    const tpp_updates_slot_ops *s = &d->slot.ops;
    uint32_t durable = 0u;
    CHECK(s->begin(s->user, size, 0u) == 0);
    for (uint32_t off = 0u; off < size; off += 192u) {
        const uint32_t n = size - off < 192u ? size - off : 192u;
        CHECK(s->write(s->user, off, img + off, n) == 0);
    }
    CHECK(s->sync(s->user, &durable) == 0 && durable <= size);
    CHECK(s->finish(s->user) == 0);
}

/** The fake boots a new image as a trial, keeps it when confirmed, and goes back to the
 * old one at a reset when not. */
static void trial(uint32_t profile, int confirmed) {
    fake_dev d;
    uint8_t oldi[3000], newi[2500], back[2500];
    tpp_updates_boot_info bi;
    const tpp_updates_boot_ops *b;
    uint32_t tag = 0u;
    image(oldi, sizeof oldi, 1u), image(newi, sizeof newi, 9u);
    CHECK(fake_dev_init(&d, profile, 4096u, 512u, 2u, 2u) == 0);
    fake_dev_install(&d, 0u, oldi, sizeof oldi, kV1);
    fake_dev_expect(&d, 1u, newi, sizeof newi, kV2);
    fake_dev_start(&d);
    b = &d.boot.ops;
    CHECK(b->info(b->user, &bi) == 0 && bi.running_slot == 0 && bi.target_slot == 1 &&
          bi.confirmed == 1 && bi.trial == TPP_UPDATES_TRIAL_NONE &&
          memcmp(bi.running_version, kV1, 8) == 0);
    download(&d, newi, sizeof newi);
    CHECK(d.slot.ops.read(d.slot.ops.user, 0u, back, sizeof back) == 0 &&
          memcmp(back, newi, sizeof newi) == 0);
    CHECK(d.slot.ops.image_tag(d.slot.ops.user, &tag) == 0 &&
          tag == d.boot.image[1].tag && tag != 0u);
    CHECK(b->mark_trial(b->user, bi.target_slot) == 0);
    CHECK(b->info(b->user, &bi) == 0 && bi.trial == TPP_UPDATES_TRIAL_PENDING);
    CHECK(b->reboot(b->user) == 0 && d.cut.dead);
    CHECK(b->confirm(b->user) != 0 ||
          d.boot.unconfirmed == 0u); /* the power is off: the image is not confirmed by a
                                        call that cannot run */
    fake_dev_restart(&d, TPP_UPDATES_RESET_SOFTWARE);
    CHECK(b->info(b->user, &bi) == 0 &&
          bi.trial == TPP_UPDATES_TRIAL_RUNNING_UNCONFIRMED && bi.confirmed == 0 &&
          memcmp(bi.running_version, kV2, 8) == 0 && bi.running_image_tag == tag);
    if (confirmed) {
        CHECK(b->confirm(b->user) == 0 && b->confirm(b->user) == 0);
        fake_dev_restart(&d, TPP_UPDATES_RESET_POWER_ON);
        CHECK(b->info(b->user, &bi) == 0 && bi.trial == TPP_UPDATES_TRIAL_NONE &&
              bi.confirmed == 1 && memcmp(bi.running_version, kV2, 8) == 0);
    } else {
        fake_dev_restart(&d, TPP_UPDATES_RESET_WATCHDOG); /* a reset in the trial: the old
                                                             image comes back */
        CHECK(b->info(b->user, &bi) == 0 && bi.confirmed == 1 &&
              memcmp(bi.running_version, kV1, 8) == 0 &&
              bi.reset_reason == TPP_UPDATES_RESET_WATCHDOG);
        CHECK(bi.trial == (profile == FAKE_BOOT_ESP ? TPP_UPDATES_TRIAL_REVERTED
                                                    : TPP_UPDATES_TRIAL_NONE));
    }
    CHECK(d.boot.bad_boots == 0u && d.slots.violations == 0u &&
          d.store_flash.violations == 0u);
    fake_dev_free(&d);
}

/** The fake slot keeps the rules of the slot table: no space, one write at a time, the
 * units of the flash. */
static void rules(void) {
    fake_dev d;
    uint8_t img[600], got[16];
    uint32_t durable = 0u;
    const tpp_updates_slot_ops *s;
    image(img, sizeof img, 3u);
    CHECK(fake_dev_init(&d, FAKE_BOOT_ESP, 4096u, 512u, 2u, 2u) == 0);
    s = &d.slot.ops;
    CHECK(s->begin(s->user, 8192u, 0u) == TPP_UPDATES_E_NO_SPACE &&
          s->begin(s->user, 600u, 100u) != 0 && s->begin(s->user, 600u, 0u) == 0 &&
          s->begin(s->user, 600u, 0u) == TPP_UPDATES_E_BAD_STATE);
    CHECK(s->write(s->user, 5u, img, 16u) != 0); /* not where the last write ended */
    CHECK(s->write(s->user, 0u, img, 20u) !=
          0); /* a length that is not a multiple of 16 and does not end the image */
    CHECK(s->write(s->user, 0u, img, 288u) == 0 &&
          s->write(s->user, 288u, img + 288u, 304u) == 0 &&
          s->write(s->user, 592u, img + 592u, 8u) ==
              0); /* the end of the image: 8 bytes wait in the buffer */
    CHECK(s->sync(s->user, &durable) == 0 && durable == 592u); /* sync never pads */
    CHECK(s->read(s->user, 592u, got, 8u) == 0 &&
          got[0] == 0xFFu); /* the partial unit is not on flash yet */
    CHECK(s->finish(s->user) == 0 && s->read(s->user, 592u, got, 16u) == 0 &&
          memcmp(got, img + 592u, 8) == 0 && got[8] == 0xFFu);
    d.slot.reject_finish = 1u;
    CHECK(s->begin(s->user, 16u, 0u) == 0 && s->write(s->user, 0u, img, 16u) == 0 &&
          s->finish(s->user) ==
              TPP_UPDATES_E_REJECTED); /* the programmed unit is erased when the writes
                                          reach it; the platform refuses the image */
    CHECK(d.slots.violations == 0u);
    d.hooks.precheck(d.hooks.user, &durable);
    CHECK(d.h.prechecks == 1u && d.clock.now_ms(d.clock.user) == 0u);
    d.now_ms = 1500u;
    CHECK(d.clock.now_ms(d.clock.user) == 1500u);
    fake_dev_free(&d);
}

/** The flags of the profiles, and a platform without trial that boots the new image for
 * good. */
static void flags_and_notrial(void) {
    fake_dev d;
    uint8_t oldi[64];
    tpp_updates_boot_info bi;
    const tpp_updates_boot_ops *b;
    image(oldi, sizeof oldi, 1u);
    CHECK(fake_dev_init(&d, FAKE_BOOT_NOTRIAL, 4096u, 512u, 2u, 2u) == 0);
    fake_dev_install(&d, 0u, oldi, sizeof oldi, kV1);
    fake_dev_start(&d);
    b = &d.boot.ops;
    CHECK(b->info(b->user, &bi) == 0 && (bi.capabilities & TPP_UPDATES_CAP_TRIAL) == 0u);
    CHECK(b->mark_trial(b->user, 1u) == TPP_UPDATES_E_UNSUPPORTED &&
          b->cancel_trial(b->user) == TPP_UPDATES_E_UNSUPPORTED);
    fake_dev_free(&d);
    CHECK(fake_dev_init(&d, FAKE_BOOT_ESP, 4096u, 512u, 2u, 2u) == 0);
    fake_dev_install(&d, 0u, oldi, sizeof oldi, kV1);
    fake_dev_start(&d);
    d.boot.reject_mark = 1u;
    CHECK(b->mark_trial(b->user, 1u) == TPP_UPDATES_E_REJECTED &&
          b->mark_trial(b->user, 0u) ==
              TPP_UPDATES_E_INVALID_ARGUMENT); /* only the target slot can be marked */
    d.boot.reject_mark = 0u, d.boot.fail_mark_after = 1u;
    CHECK(b->mark_trial(b->user, 1u) ==
          TPP_UPDATES_E_IO); /* part of the effect is there: a trial is pending, and the
                                core must cancel it */
    CHECK(b->info(b->user, &bi) == 0 && bi.trial == TPP_UPDATES_TRIAL_PENDING);
    CHECK(b->cancel_trial(b->user) == 0 && b->info(b->user, &bi) == 0 &&
          bi.trial == TPP_UPDATES_TRIAL_NONE && b->cancel_trial(b->user) == 0);
    d.cut.at = d.cut.count + 1u,
    d.cut.mode =
        FAKE_CUT_BEFORE; /* a cut before mark_trial: no effect, and the power is off */
    d.boot.fail_mark_after = 0u;
    CHECK(b->mark_trial(b->user, 1u) == TPP_UPDATES_E_IO && d.cut.dead &&
          b->info(b->user, &bi) == 0 && bi.trial == TPP_UPDATES_TRIAL_NONE);
    fake_dev_free(&d);
}

/** Runs the checks of the fakes for every boot profile; 0 when every check passes. */
int main(void) {
    flags_and_notrial();
    for (uint32_t p = FAKE_BOOT_ESP; p <= FAKE_BOOT_MCUBOOT; p++) {
        trial(p, 1);
        trial(p, 0);
    }
    rules();
    return CHECK_RESULT("fake_test");
}
