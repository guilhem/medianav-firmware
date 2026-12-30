/* SPDX-License-Identifier: MIT */
/* Settings pages. Content area is x24..776, y88..383. */
#include "view.h"
#include <string.h>

enum { ROW_TOP = 150, ROW_STEP = 80, ROW_HEIGHT = 73 };

static const struct Row {
    enum TextId label;
    enum Setting setting;
} sound[] = {{T_FADER, FADER}, {T_BALANCE, BALANCE}, {T_AUTO_VOLUME, AUTO_VOLUME}},
  tone[] = {{T_BASS, BASS}, {T_MID, MID}, {T_TREBLE, TREBLE}},
  options[] = {{T_RDS, RDS}, {T_TRAFFIC, TRAFFIC}, {T_REGIONAL, REGIONAL}};

static const struct Row *rows(void)
{
    return ui.page == SOUND ? sound : ui.page == TONE ? tone : options;
}

static int known(void)
{
    return ui.enabled && ui.audio.source >= 0;
}

/* An unavailable snapshot leaves the settings at zero, so check the source too. */
static int setting(enum Setting which)
{
    int value = ui.audio.setting[which];
    int low = which > AUTO_VOLUME && which < RDS ? 123 : 0;
    int high = which == AUTO_VOLUME ? 5 : which < RDS ? 133 : 1;
    return known() && value >= low && value <= high ? value : -1;
}

static LabRect row(int index)
{
    return (LabRect){24, ROW_TOP + ROW_STEP * index, 752, ROW_HEIGHT};
}

void settings_layout(void)
{
    if (ui.page != SETTINGS)
        back_button();
    switch (ui.page) {
    case SETTINGS: {
        static const char *const languages[] = {"Français", "English", "Español", "Italiano", "Deutsch"};
        for (unsigned i = 0; i < LANG_COUNT; ++i)
            button((LabRect){166 + 124 * (int)i, 88, 114, 52}, languages[i], LANGUAGE, i, ui.language == i);
        static const struct {
            enum TextId label;
            enum Page page;
            enum Icon symbol;
        } menu[] = {{T_SOUND, SOUND, SPEAKER}, {T_TONE, TONE, TONE_BARS},
                    {T_RADIO_OPTIONS, OPTIONS, RECEIVER}, {T_APPEARANCE, APPEARANCE, SUN},
                    {T_CLOCK, CLOCK, CLOCK_FACE}, {T_TRIP_ECO, TRIP, ROUTE},
                    {T_BLUETOOTH, BLUETOOTH, BT}, {T_SYSTEM, SYSTEM, SYSTEM_INFO}};
        for (int i = 0; i < 8; i++)
            control((LabRect){24 + 191 * (i % 4), 150 + 122 * (i / 4), 179, 111},
                    tr(menu[i].label), GO, menu[i].page, -1, menu[i].symbol, MENU);
        break;
    }
    case SOUND:
    case TONE:
        for (int i = 0; i < 3; i++) {
            enum Setting which = rows()[i].setting;
            int valid = setting(which) >= 0, y = row(i).y + 8;
            control((LabRect){440, y, 96, 56}, "-", valid ? LAB_LESS : LAB_NONE, which, -1, MINUS, SYMBOL);
            control((LabRect){664, y, 96, 56}, "+", valid ? LAB_MORE : LAB_NONE, which, -1, PLUS, SYMBOL);
        }
        break;
    case OPTIONS:
        for (int i = 0; i < 3; i++) {
            enum Setting which = options[i].setting;
            int value = setting(which);
            button((LabRect){560, row(i).y + 8, 200, 56},
                   value < 0 ? "--" : tr(value ? T_ENABLED : T_DISABLED),
                   value < 0 ? LAB_NONE : value ? LAB_LESS : LAB_MORE, which, value == 1);
        }
        break;
    case APPEARANCE: {
        static const enum TextId themes[] = {T_AUTO_THEME, T_DAY, T_NIGHT};
        static const enum Icon icons[] = {AUTO_THEME, SUN, MOON};
        for (int i = 0; i < 3; i++)
            control((LabRect){24 + 254 * i, 150, 244, 132}, tr(themes[i]), THEME, i, ui.theme == i, icons[i], MENU);
        break;
    }
    case CLOCK:
        button((LabRect){540, 158, 106, 56}, "24 h", CLOCK_FORMAT, 0, !ui.twelve);
        button((LabRect){654, 158, 106, 56}, "12 h", CLOCK_FORMAT, 1, !!ui.twelve);
        for (int i = 1; i < 3; i++) {
            int step = i == 1 ? 60 : 1, y = row(i).y + 8;
            control((LabRect){540, y, 106, 56}, "-", CLOCK_ADJUST, -step, -1, MINUS, SYMBOL);
            control((LabRect){654, y, 106, 56}, "+", CLOCK_ADJUST, step, -1, PLUS, SYMBOL);
        }
        break;
    case SYSTEM:
        icon_button((LabRect){366, 88, 200, 52}, tr(T_BLUETOOTH), GO, BLUETOOTH, -1, BT);
        icon_button((LabRect){576, 88, 200, 52}, tr(T_QUIT), LAB_QUIT, 0, -1, POWER);
        break;
    case BLUETOOTH: {
        enum BlueStatus status = ui.bluetooth.status;
        icon_button((LabRect){576, 88, 200, 52}, tr(T_REFRESH),
               status == BLUE_READY || status == BLUE_TIMEOUT || status == BLUE_OFFLINE ?
               LAB_BLUE_REFRESH : LAB_NONE, 0, -1, RELOAD);
        enum BlueVisibility visibility = ui.bluetooth.visibility;
        int pairing = visibility >= BLUE_OPENING;
        int allowed = pairing ? visibility < BLUE_CLOSING :
                      status == BLUE_READY && ui.bluetooth.paired >= 0;
        icon_button((LabRect){176, 88, 206, 52}, tr(pairing ? T_CANCEL : T_PAIR),
                    allowed ? LAB_BLUE_PAIR : LAB_NONE, !pairing, allowed && !pairing, pairing ? NONE : PLUS);
        break;
    }
    default:
        break;
    }
}

static char *append_hex(char *out, unsigned value, int digits)
{
    out = append(out, "0x");
    while (digits--)
        *out++ = "0123456789ABCDEF"[value >> (4 * digits) & 15];
    *out = 0;
    return out;
}

static void title(const char *label)
{
    text(184, 123, TITLE, label, p->ink);
}

static void audio_rows(const char *heading)
{
    title(heading);
    if (!known() || ui.status)
        centered((LabRect){423, 88, 353, 52}, BUTTON, tr(!known() ? T_MANAGER_UNAVAILABLE :
                 ui.status < 0 ? T_UNCONFIRMED : T_IN_PROGRESS), ui.status > 0 ? p->accent : p->caution);
    for (int i = 0; i < 3; i++) {
        LabRect r = row(i);
        panel(r);
        if (ui.page == OPTIONS) {
            text(48, r.y + 45, TITLE, tr(rows()[i].label), p->ink);
            continue;
        }
        text(48, r.y + 35, TITLE, tr(rows()[i].label), p->ink);
        enum Setting which = rows()[i].setting;
        int value = setting(which);
        char label[8] = "--";
        int steps = which == AUTO_VOLUME ? 5 : 11;
        for (int j = 0; j < steps; ++j) {
            int active = value >= 0 && (which == AUTO_VOLUME ? j < value : j == value - 123);
            round_fill((LabRect){48 + j * (330 / steps), r.y + 51, 330 / steps - 4, 6}, 3,
                       active ? p->accent : p->edge);
        }
        if (value >= 0) {
            if (which != AUTO_VOLUME)
                value -= 128;
            append_number(which != AUTO_VOLUME && value > 0 ? append(label, "+") : label, value);
        }
        centered((LabRect){536, r.y + 8, 128, 56}, TITLE, label, p->ink);
    }
}

static void appearance(void)
{
    title(tr(T_APPEARANCE));
    panel((LabRect){24, 296, 752, 84});
    text(48, 330, BODY, tr(T_AUTO_LIGHTS), p->ink);
    text(48, 360, BODY, tr(ui.vehicle.flags < 0 ? T_LIGHTS_UNKNOWN :
         ui.vehicle.flags & MICOM_LIGHTS ? T_LIGHTS_ON : T_LIGHTS_OFF), p->low);
}

static void clock_page(void)
{
    title(tr(T_CLOCK));
    panel((LabRect){24, 150, 352, 233});
    centered((LabRect){24, 168, 352, 26}, BUTTON, tr(T_DISPLAY_TIME), p->low);
    char now[9];
    clock_label(now);
    centered((LabRect){24, 184, 352, 80}, DISPLAY, now, p->ink);

    int offset = ui.clock_offset > 720 ? ui.clock_offset - 1440 : ui.clock_offset;
    int size = offset < 0 ? -offset : offset;
    char label[40];
    char *end = append(label, tr(T_LOCAL_OFFSET));
    end = append(end, offset < 0 ? " -" : " +");
    end = append_number(end, size / 60);
    end = append(end, " h ");
    append_two(end, size % 60);
    centered((LabRect){24, 276, 352, 30}, BODY, label, p->ink);
    centered((LabRect){24, 320, 352, 24}, CAPTION, tr(T_CLOCK_HINT_1), p->low);
    centered((LabRect){24, 342, 352, 24}, CAPTION, tr(T_CLOCK_HINT_2), p->low);

    static const enum TextId labels[] = {T_FORMAT, T_HOURS, T_MINUTES};
    for (int i = 0; i < 3; i++) {
        LabRect r = {392, row(i).y, 384, ROW_HEIGHT};
        panel(r);
        text(412, r.y + 45, TITLE, tr(labels[i]), p->ink);
    }
}

static void system_row(int index, const char *heading, const char *value)
{
    int y = 152 + 46 * index;
    if (!index)
        panel((LabRect){24, 150, 752, 233});
    else
        fill((LabRect){46, y, 708, 1}, p->edge);
    text(48, y + 29, BODY, heading, p->low);
    Color ink = p->ink;
    if (ui.page == BLUETOOTH) {
        const Bluetooth *bt = &ui.bluetooth;
        if (!index && (bt->visibility == BLUE_PAIR_FAILED || bt->status == BLUE_TIMEOUT ||
                       bt->status == BLUE_OFFLINE))
            ink = p->caution;
        else if ((!index && bt->status == BLUE_READY) || (index == 2 && bt->hands_free == 1) ||
                 (index == 3 && bt->remote == 1))
            ink = p->good;
    }
    text(752 - text_width(BUTTON, value), y + 29, BUTTON, value, ink);
}

int lab_bluetooth_ringing(void)
{
    return ui.bluetooth.call == BLUE_RINGING;
}

int lab_bluetooth_call(void)
{
    return ui.bluetooth.call != BLUE_IDLE;
}

int lab_set_bluetooth(const Bluetooth *bt)
{
    if (!memcmp(&ui.bluetooth, bt, sizeof *bt))
        return 0;
    if (bt->call != ui.bluetooth.call || bt->remote != ui.bluetooth.remote ||
        bt->visibility != ui.bluetooth.visibility)
        lab_cancel();
    /* A new call takes the screen; its end gives back the page the driver was on. */
    if (bt->call && !ui.bluetooth.call) {
        ui.before_call = ui.page;
        ui.before_origin = ui.origin;
        ui.page = CALL;
        ui.dark = 0;
    } else if (!bt->call && ui.page == CALL) {
        ui.page = ui.before_call;
        ui.origin = ui.before_origin;
    }
    ui.bluetooth = *bt;
    return 1;
}

static const char *profile(int connected)
{
    return tr(connected < 0 ? T_UNKNOWN : connected ? T_CONNECTED : T_DISCONNECTED);
}

static void bluetooth_page(void)
{
    static const enum TextId states[] = {
        T_SERVICE_ABSENT, T_SERVICE_DETECTED, T_CHECKING, T_NO_RESPONSE, T_UNAVAILABLE, T_READY, T_CHECKING
    };
    static const enum TextId calls[] = {T_NONE, T_INCOMING, T_OUTGOING, T_ACTIVE};
    const Bluetooth *bt = &ui.bluetooth;
    if (bt->visibility >= BLUE_OPENING) {
        panel((LabRect){24, 150, 752, 233});
        if (bt->visibility != BLUE_VISIBLE) {
            centered((LabRect){24, 230, 752, 60}, TITLE,
                     tr(bt->visibility == BLUE_OPENING ? T_VISIBILITY_ON : T_VISIBILITY_OFF), p->ink);
            return;
        }
        char code[12] = "";
        centered((LabRect){24, 160, 752, 40}, BODY, tr(T_ENTER_CODE), p->low);
        centered((LabRect){24, 214, 752, 90}, DISPLAY, number(code + 11, bt->pin), p->ink);
        centered((LabRect){24, 320, 752, 40}, BODY, tr(T_VISIBILITY_LIMIT), p->low);
        return;
    }
    system_row(0, tr(T_BT_MODULE), tr(bt->visibility == BLUE_PAIR_FAILED ? T_PAIR_FAILED : states[bt->status]));
    char digits[12] = "";
    system_row(1, tr(T_PAIRED_DEVICES), bt->paired < 0 ? "--" : number(digits + 11, bt->paired));
    system_row(2, tr(T_HANDS_FREE), profile(bt->hands_free));
    system_row(3, tr(T_MEDIA_CONTROLS), profile(bt->remote));
    system_row(4, tr(T_BT_CALL), bt->call ? tr(calls[bt->call]) : "--");
}

static void system_page(void)
{
    title(tr(T_SYSTEM));
    system_row(0, tr(T_SUPPORTED_VERSION), "9.1.3");
    system_row(1, tr(T_RADIO_MANAGER), tr(known() ? T_AVAILABLE :
               ui.audio.source >= 0 ? T_READ_ONLY : T_UNAVAILABLE));
    system_row(2, tr(T_LAST_COMMAND),
               !known() ? "--" : tr(ui.status == 1 ? T_PENDING :
               ui.status < 0 ? T_COMMAND_UNCONFIRMED : T_NONE_PENDING));
    char message[40] = "--";
    if (ui.seen) {
        char *end = append_hex(message, ui.code, 4);
        end = append(end, " / ");
        append_hex(end, ui.value, 8);
    }
    system_row(3, tr(T_MESSAGE), message);
    system_row(4, tr(T_BT_SERVICE), tr(ui.bluetooth.status ? T_DETECTED : T_NOT_DETECTED));
}

void settings_draw(void)
{
    if (ui.save_error && (ui.page == APPEARANCE || ui.page == CLOCK))
        text(370, 119, BODY, tr(T_SAVE_ERROR), p->caution);
    switch (ui.page) {
    case SETTINGS:
        captioned((LabRect){24, 88, 132, ui.save_error ? 28 : 52}, GLOBE, BUTTON, tr(T_LANGUAGE), p->ink);
        if (ui.save_error)
            centered((LabRect){16, 116, 148, 24}, CAPTION, tr(T_NOT_SAVED), p->caution);
        break;
    case SOUND: audio_rows(tr(T_SOUND)); break;
    case TONE: audio_rows(tr(T_TONE)); break;
    case OPTIONS: audio_rows(tr(T_RADIO_OPTIONS)); break;
    case APPEARANCE: appearance(); break;
    case CLOCK: clock_page(); break;
    case SYSTEM: system_page(); break;
    case BLUETOOTH: bluetooth_page(); break;
    default: break;
    }
}
