/* SPDX-License-Identifier: MIT */
#include <assert.h>
#include <stdio.h>
#include <limits.h>
#include <string.h>

#include "view.h"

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

static void tap(int x, int y, enum LabAction kind, int value)
{
    LabRequest r = lab_tap(x, y);
    if (r.kind != kind || r.value != value)
        fprintf(stderr, "Page %d tap at (%d,%d) got %d,%d expected %d,%d\n", ui.page, x, y, r.kind, r.value, kind, value);
    assert(r.kind == kind && r.value == value);
}

static void check_controls(void)
{
    LabControl control, other;
    int count = 0;
    while (lab_control(count, &control)) {
        LabRect a = control.bounds;
        assert(count < 24 && control.label && control.label[0]);
        assert(a.x >= 0 && a.y >= 0 && a.x + a.width <= LAB_WIDTH && a.y + a.height <= LAB_HEIGHT);
        assert(a.width >= 44 && a.height >= 44);
        for (int i = 0; i < count; ++i) {
            assert(lab_control(i, &other));
            LabRect b = other.bounds;
            assert(a.x + a.width <= b.x || b.x + b.width <= a.x ||
                   a.y + a.height <= b.y || b.y + b.height <= a.y);
        }
        ++count;
    }
    assert(!lab_control(INT_MIN, &control) && !lab_control(INT_MAX, &control));
    lab_draw(pixels);
}

static void check_home(void)
{
    lab_reset();
    for (int status = LAB_NO_PHONE; status <= LAB_PHONE_ERROR; ++status) {
        int live = status == LAB_PHONE_READY || status == LAB_PHONE_RETRY;
        int ended = status == LAB_PHONE_ENDED || status == LAB_PHONE_INTERRUPTED;
        enum LabAction expected = live ? LAB_RESUME_PHONE : ended ? LAB_RELAUNCH_PHONE : LAB_NONE;
        lab_set_phone(status, 15, LAB_PLAYING);
        check_controls();
        assert(!strcmp(label(4), "Veille"));
        assert(!strcmp(label(expected ? 6 : 5), "Radio FM"));
        assert(!strcmp(label(7), expected ? "Android Auto" : ""));
        tap(536, 46, expected, 0);
        tap(592, 204, expected, 0);
        tap(702, 199, expected, 0);
        tap(588, 307, expected, 0);
        assert(lab_volume() == 6);
        tap(714, 46, LAB_NONE, 0);
        assert(lab_standby());
        check_controls();
        tap(140, 180, LAB_NONE, 0);
        assert(!lab_standby() && ui.page == HOME);
    }
    tap(140, 180, LAB_NONE, 0);
    assert(ui.page == RADIO);
    lab_micom_event(0x70, 0);
    assert(lab_standby() && !*label(0));
    tap(140, 180, LAB_NONE, 0);
    assert(lab_standby() && lab_key(7, 0).kind == LAB_NONE);
    lab_micom_event(0x71, 0);
    assert(!lab_standby());
}

static void check_radio(void)
{
    lab_reset();
    MicomAudio a = {.source = 0, .volume = 10, .station = {94700, "TEST", "Texte RDS"},
                    .listed = -1, .preset = -1};
    lab_show_radio();
    lab_set_audio(&a, 0, 0);
    tap(294, 117, LAB_NONE, 0);
    tap(92, 337, LAB_NONE, 0);
    tap(704, 337, LAB_NONE, 0);
    assert(lab_set_audio(&a, 1, 0) && !lab_set_audio(&a, 1, 0));
    check_controls();
    snapshot();
    tap(74, 117, LAB_NONE, 0);
    tap(184, 117, LAB_SOURCE, SRC_AM);
    tap(294, 117, LAB_SOURCE, SRC_AUX);
    tap(404, 117, LAB_SOURCE, SRC_USB);
    tap(92, 337, LAB_STEP, -1);
    tap(431, 337, LAB_STEP, 1);
    tap(200, 337, LAB_SEEK, -1);
    tap(320, 337, LAB_SEEK, 1);
    tap(585, 337, LAB_VOLUME, -1);
    tap(704, 337, LAB_VOLUME, 1);
    tap(690, 226, LAB_SILENCE, 10);
    assert(!changed() && lab_volume() == 6);
    assert(lab_set_audio(&a, 1, 1) && changed());
    tap(184, 117, LAB_NONE, 0);
    tap(92, 337, LAB_NONE, 0);
    tap(704, 337, LAB_NONE, 0);
    snapshot();
    assert(lab_set_audio(&a, 1, -1) && changed());
    tap(431, 337, LAB_STEP, 1);
    a.volume = 0;
    lab_set_audio(&a, 1, 0);
    tap(690, 226, LAB_RESTORE, 10);
    tap(585, 337, LAB_NONE, 0);
    a.volume = 31;
    lab_set_audio(&a, 1, 0);
    tap(704, 337, LAB_NONE, 0);
    for (int i = 1; i < 10; ++i) {
        a.source = i;
        lab_set_audio(&a, 1, 0);
        tap(92, 337, LAB_NONE, 0);
        tap(62, 424, LAB_NONE, 0);
        tap(140, 180, LAB_SOURCE, SRC_FM);
        tap(306, 424, LAB_SOURCE, SRC_FM);
    }
    a.source = 0;
    a.band = 1;
    a.station.khz = 900;
    lab_set_audio(&a, 1, 0);
    tap(306, 424, LAB_SOURCE, SRC_FM);
    a.band = 0;
    a.station.khz = 87600;
    strcpy(a.name[2], "RIVAGE");
    strcpy(a.name[47], "AURORE");
    lab_set_audio(&a, 1, 0);
    assert(lab_key(6, 0).kind == LAB_SEEK && lab_key(7, 0).value == -1);
    assert(lab_key(3, 0).kind == LAB_SOURCE && lab_key(3, 0).value == SRC_AM);
    tap(540, 112, LAB_NONE, 0);
    assert(ui.page == PRESETS);
    check_controls();
    tap(80, 175, LAB_NONE, 0);
    tap(650, 114, LAB_NONE, 0);
    assert(ui.saving);
    tap(650, 340, LAB_STORE, 11);
    assert(!ui.saving && lab_key(6, 0).value == 2);
    tap(480, 175, LAB_RECALL, 2);
    assert(ui.page == RADIO);
    assert(lab_key(5, 0).kind == LAB_NONE && ui.page == STATIONS);
    check_controls();
    tap(552, 112, LAB_SCAN, 0);
    a.scanning = 1;
    lab_set_audio(&a, 1, 0);
    tap(552, 112, LAB_STOP_SCAN, 0);
    a.scanning = 0;
    lab_set_audio(&a, 1, 0);
    for (int i = 0; i < 4; ++i)
        tap(752, 110, LAB_NONE, 0);
    assert(ui.scroll == 3);
    tap(620, 340, LAB_RECALL, 47);
    assert(ui.page == RADIO);
}

static void check_media(void)
{
    lab_reset();
    tap(483, 424, LAB_NONE, 0);
    for (unsigned mask = 0; mask < 16; ++mask) {
        lab_set_phone(LAB_PHONE_READY, mask, LAB_PLAYING);
        check_controls();
        tap(92, 313, mask & 1 ? LAB_PREVIOUS : LAB_NONE, 0);
        tap(231, 313, mask & 2 ? LAB_PLAY_PAUSE : LAB_NONE, 0);
        tap(410, 313, mask & 4 ? LAB_NEXT : LAB_NONE, 0);
        tap(400, 141, mask & 8 ? LAB_NAVIGATION : LAB_NONE, 0);
        assert(lab_key(6, 0).kind == (mask & 4 ? LAB_NEXT : LAB_NONE));
    }
    tap(680, 184, LAB_NONE, 0);
    assert(lab_volume() == 0);
    tap(680, 184, LAB_NONE, 0);
    assert(lab_volume() == 6);
    tap(573, 287, LAB_NONE, 0);
    assert(lab_volume() == 5);
    assert(lab_key(7, 1).kind == LAB_PREVIOUS);
    assert(lab_key(3, 1).kind == LAB_NONE);
    MicomAudio radio = {.source = 0};
    lab_set_audio(&radio, 1, 0);
    assert(lab_key(6, 1).kind == LAB_NEXT);
    lab_set_phone(LAB_PHONE_READY, 15, LAB_PAUSED);
    assert(lab_key(6, 1).kind == LAB_SEEK && lab_key(7, 1).value == -1);
    assert(lab_key(7, 0).kind == LAB_PREVIOUS);
    lab_set_phone(LAB_PHONE_READY, 15, LAB_UNREPORTED);
    assert(lab_key(7, 1).kind == LAB_SEEK);
    lab_set_phone(LAB_PHONE_UNPLUGGED, 0, LAB_UNREPORTED);
    lab_set_player(LAB_USB_READY);
    check_controls();
    tap(60, 300, LAB_PLAY_AVI, 0);
    tap(720, 300, LAB_NONE, 0);
    tap(60, 300, LAB_PLAY_MKV, 0);
}

static void check_settings(void)
{
    lab_reset();
    assert(!lab_set_lights(-1) && lab_night());
    assert(lab_set_lights(1) && !lab_set_lights(1) && lab_night());
    assert(lab_set_lights(0) && !lab_night());
    MicomAudio a = {.setting = {0, 128, 128, 128, 128, 128, 1, 0, 1}};
    lab_set_audio(&a, 1, 0);
    lab_set_phone(LAB_PHONE_READY, 15, LAB_PLAYING);
    for (int i = 0; i < 8; ++i) {
        tap(680, 424, LAB_NONE, 0);
        check_controls();
        tap(113 + i % 4 * 191, 159 + i / 4 * 150, LAB_NONE, 0);
        assert(ui.page == (enum Page)(SOUND + i));
        check_controls();
        if (ui.page == SOUND) {
            tap(712, 178, LAB_MORE, FADER);
            tap(488, 342, LAB_NONE, 0);
        } else if (ui.page == OPTIONS) {
            tap(660, 178, LAB_LESS, RDS);
            tap(660, 260, LAB_MORE, TRAFFIC);
        } else if (ui.page == APPEARANCE) {
            tap(658, 203, LAB_NONE, 0);
            assert(lab_night());
            tap(146, 203, LAB_NONE, 0);
            assert(!lab_night());
        } else if (ui.page == CLOCK) {
            char clock[9];
            lab_set_clock(23, 59);
            tap(700, 342, LAB_NONE, 0);
            clock_label(clock);
            assert(!strcmp(clock, "00:00"));
            tap(700, 178, LAB_NONE, 0);
            clock_label(clock);
            assert(!strcmp(clock, "12:00 AM"));
        } else if (ui.page == SYSTEM)
            tap(676, 112, LAB_QUIT, 0);
    }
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
    check_media();
    check_radio();
    check_settings();
    check_notification();
    return 0;
}
