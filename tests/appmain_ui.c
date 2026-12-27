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
    assert(lab_tap(208, 204) == LAB_NONE && lab_radio()); /* Radio tile, audio unavailable. */
    assert(lab_control(11, &control) && !lab_control(12, &control)); /* Nav, Quit, 7 radio controls. */
    assert(lab_tap(62, 424) == LAB_NONE && !lab_radio()); /* Native Accueil. */
}

static const int radio_taps[7][2] = {
    {145, 124}, {400, 124}, {655, 124}, {146, 337}, {375, 337}, {585, 337}, {704, 337},
};

/* Taps every radio control: bit i of sent expects the matching command, else LAB_NONE. */
static void check_commands(unsigned sent)
{
    snapshot();
    for (int i = 0; i < 7; ++i)
        assert(lab_tap(radio_taps[i][0], radio_taps[i][1]) ==
               (sent & 1u << i ? (enum LabAction)(LAB_SOURCE_FM + i) : LAB_NONE));
    assert(!changed() && lab_volume() == 6); /* Requests only, never the phone volume. */
}

static void check_radio(void)
{
    enum { FM = 1, AUX = 2, USB = 4, STEPS = 24, DOWN = 32, UP = 64, ALL = FM | AUX | USB };
    LabControl control, other;
    lab_reset();
    lab_set_radio(&(RadioStation){94700, "TEST", "Texte RDS"});
    lab_show_radio();
    check_commands(0); /* Nothing confirmed yet. */
    assert(!lab_set_audio(-1, -1, 0));
    assert(lab_set_audio(0, 10, 0) == 1 && !lab_set_audio(0, 10, 0));
    check_commands(AUX | USB | STEPS | DOWN | UP);
    snapshot();
    assert(lab_set_audio(0, 10, 1) && changed());
    check_commands(0);
    snapshot();
    assert(lab_set_audio(0, 10, -1) && changed());
    check_commands(AUX | USB | STEPS | DOWN | UP); /* Retry after a failure. */
    lab_set_audio(1, 0, 0);
    check_commands(FM | USB | UP);
    lab_set_audio(2, 31, 0);
    check_commands(FM | AUX | DOWN);
    lab_set_audio(5, -1, 0);
    check_commands(ALL);
    lab_set_audio(9, 4, 0); /* No active route. */
    check_commands(ALL | DOWN | UP);
    lab_set_audio(-1, 4, 0);
    check_commands(0);
    lab_set_audio(10, 32, 0); /* Out of range reads as unavailable. */
    assert(!lab_set_audio(-1, -1, 0));
    lab_set_radio(&(RadioStation){0}); /* FM without a frequency, maybe AM. */
    lab_set_audio(0, 10, 0);
    check_commands(ALL | DOWN | UP);

    assert(lab_control(5, &control) && !control.selected);
    assert(lab_tap(306, 424) == LAB_SOURCE_FM); /* The radio may still be on AM. */
    lab_set_radio(&(RadioStation){94700, "TEST", ""});
    assert(lab_control(5, &control) && control.selected);

    /* The tab and the Home tile ask for FM only when it is not the source. */
    static const struct { int source, pending; enum LabAction sent; } opens[] = {
        {-1, 0, LAB_NONE}, {0, 0, LAB_NONE}, {1, 0, LAB_SOURCE_FM},
        {9, -1, LAB_SOURCE_FM}, {2, 1, LAB_NONE},
    };
    for (int i = 0; i < 5; ++i) {
        lab_set_audio(opens[i].source, 10, opens[i].pending);
        assert(!lab_tap(62, 424));
        assert(lab_tap(306, 424) == opens[i].sent && lab_radio());
        assert(!lab_tap(62, 424));
        assert(lab_tap(208, 204) == opens[i].sent && lab_radio());
    }

    /* With a phone: no mute or phone volume here, and they stay on the other pages. */
    lab_set_phone(LAB_PHONE_READY, 15, LAB_PLAYING);
    lab_set_audio(0, 10, 0);
    lab_set_radio(&(RadioStation){94700, "TEST", ""});
    int count = 0;
    while (lab_control(count, &control)) {
        LabRect a = control.bounds;
        assert(a.x >= 0 && a.y >= 0 && a.x + a.width <= LAB_WIDTH && a.y + a.height <= LAB_HEIGHT);
        for (int i = 0; i < count; ++i) {
            lab_control(i, &other);
            LabRect b = other.bounds;
            assert(a.x + a.width <= b.x || b.x + b.width <= a.x ||
                   a.y + a.height <= b.y || b.y + b.height <= a.y);
        }
        ++count;
    }
    assert(count == 13);
    check_commands(AUX | USB | STEPS | DOWN | UP);
    assert(!lab_tap(682, 424) && !lab_tap(588, 307) && lab_volume() == 5);
    assert(!lab_set_audio(0, 10, 0)); /* Phone volume left the manager volume alone. */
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
    check_radio();
    check_lights();
    check_notification();
    return 0;
}
