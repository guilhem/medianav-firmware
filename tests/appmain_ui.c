/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <limits.h>
#include <string.h>

#include "dashboard.h"

static unsigned short pixels[LAB_WIDTH * LAB_HEIGHT], before[LAB_WIDTH * LAB_HEIGHT];

static const char *label(int index)
{
    LabControl control;
    return lab_control(index, &control) ? control.label : "";
}

static void snapshot(void)
{
    lab_draw(before);
}

static int changed(void)
{
    lab_draw(pixels);
    return memcmp(pixels, before, sizeof pixels) != 0;
}

static void event(unsigned code, unsigned value)
{
    snapshot();
    lab_micom_event(code, value);
    assert(changed());
}

static void check_home(void)
{
    LabControl control;
    lab_reset();
    lab_set_radio(&(RadioStation){0});
    for (int status = LAB_NO_PHONE; status <= LAB_PHONE_ERROR; ++status) {
        int live = status == LAB_PHONE_READY || status == LAB_PHONE_RETRY;
        int ended = status == LAB_PHONE_ENDED || status == LAB_PHONE_INTERRUPTED;
        enum LabAction expected = live ? LAB_RESUME_PHONE : ended ? LAB_RELAUNCH_PHONE : LAB_NONE;
        lab_set_phone(status, 15, LAB_PLAYING);
        lab_draw(pixels);

        /* Four native pages, Radio, Quit, then the header and tile actions when they exist. */
        int count = 0;
        while (lab_control(count, &control)) {
            assert(control.bounds.x >= 0 && control.bounds.y >= 0);
            assert(control.bounds.x + control.bounds.width <= LAB_WIDTH);
            assert(control.bounds.y + control.bounds.height <= LAB_HEIGHT);
            assert(control.bounds.width >= 44 && control.bounds.height >= 44);
            ++count;
        }
        assert(count == (expected ? 8 : 6));
        assert(!strcmp(label(4), "Quitter"));
        assert(!strcmp(label(expected ? 6 : 5), "Radio FM"));
        assert(!strcmp(label(7), expected ? "Android Auto" : ""));
        assert(lab_tap(714, 46) == LAB_QUIT);
        assert(lab_tap(536, 46) == expected); /* Header button. */
        assert(lab_tap(592, 204) == expected); /* Android Auto tile. */
        assert(lab_tap(702, 199) == expected && lab_volume() == 6); /* No hidden mute. */
        assert(lab_tap(588, 307) == expected && lab_volume() == 6); /* No hidden volume. */
        assert(label(0)[0] && !lab_radio());
    }
    assert(!lab_control(INT_MIN, &control) && !lab_control(INT_MAX, &control));

    lab_set_phone(LAB_PHONE_UNPLUGGED, 0, LAB_UNREPORTED);
    assert(lab_tap(208, 204) == LAB_NONE && lab_radio()); /* Radio tile. */
    assert(!lab_control(7, &control)); /* The tuner is read-only. */
    assert(lab_tap(62, 424) == LAB_NONE && !lab_radio()); /* Native Accueil. */
}

static void check_show_radio(void)
{
    lab_reset();
    lab_set_radio(&(RadioStation){94700, "TEST", ""});
    for (int page = 0; page < 4; ++page) {
        assert(!lab_tap(118 + 188 * page, 424));
        lab_show_radio();
        assert(lab_radio() && lab_radio()->khz == 94700);
    }
}

static void check_lights(void)
{
    lab_reset();
    assert(!lab_set_lights(-1) && lab_night());
    assert(!lab_tap(682, 424)); /* Affichage. */
    assert(!strcmp(label(7), "Nuit") && !strcmp(label(8), "Jour"));

    assert(lab_set_lights(1) == 1 && lab_night()); /* First known state counts. */
    assert(lab_set_lights(1) == 0 && lab_set_lights(-1) == 0);
    assert(!strcmp(label(7), "") && !lab_tap(250, 307) && lab_night()); /* No manual override. */
    snapshot();
    assert(lab_set_lights(0) == 1 && !lab_night() && changed());

    assert(!lab_tap(62, 424));
    snapshot();
    assert(lab_set_lights(1) == 1 && changed());

    lab_reset();
    assert(lab_set_lights(0) == 1 && !lab_night());
}

static void check_notification(void)
{
    lab_reset();
    event(0x12, 0);
    event(0x12, 1);
    event(0xc9, 21 << 8);              /* 21 C. */
    event(0xc9, 21 << 8 | 2);          /* 21 F. */
    event(0xc9, (unsigned)-5 << 8);    /* -5 C. */
    event(0xc9, 0x1a2 << 8);           /* Unavailable. */
    event(0xffffffffu, 0xffffffffu);
    event(0xc9, 0x80000000u);

    /* Any unit but 2 reads as Celsius; only the raw value differs. */
    lab_micom_event(0xc9, 21 << 8);
    snapshot();
    lab_micom_event(0xc9, 21 << 8 | 1);
    lab_draw(pixels);
    for (int y = 350; y < 383; ++y)
        assert(!memcmp(pixels + y * LAB_WIDTH + 420, before + y * LAB_WIDTH + 420,
                       160 * sizeof *pixels));

    snapshot();
    lab_micom_event(0x82, 1);
    assert(changed());
    for (int y = 324; y < 383; ++y)
        assert(!memcmp(pixels + y * LAB_WIDTH + 420, before + y * LAB_WIDTH + 420,
                       160 * sizeof *pixels)); /* Ignition must not erase the temperature. */

    snapshot();
    lab_reset();
    assert(changed()); /* Reset forgets the notification. */
}

int main(void)
{
    check_home();
    check_show_radio();
    check_lights();
    check_notification();
    return 0;
}
