/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "view.h"
#include "audio.h"

Dashboard ui;
const Palette *p;

static const Palette night = {
    .base = RGB(7, 15, 29), .surface = RGB(20, 34, 54), .raised = RGB(35, 54, 80),
    .edge = RGB(52, 73, 99), .ink = RGB(241, 247, 255), .low = RGB(174, 193, 219),
    .accent = RGB(126, 193, 255), .tint = RGB(24, 58, 97), .on_accent = RGB(5, 28, 57),
    .caution = RGB(255, 195, 106), .disabled = RGB(116, 137, 161),
    .good = RGB(91, 222, 181), .danger = RGB(255, 126, 135), .bar = RGB(14, 26, 43),
};
static const Palette day = {
    .base = RGB(234, 240, 249), .surface = RGB(255, 255, 255), .raised = RGB(218, 231, 248),
    .edge = RGB(198, 211, 231), .ink = RGB(14, 32, 59), .low = RGB(65, 87, 116),
    .accent = RGB(21, 78, 201), .tint = RGB(223, 236, 255), .on_accent = RGB(255, 255, 255),
    .caution = RGB(145, 70, 0), .disabled = RGB(100, 119, 144),
    .good = RGB(0, 112, 82), .danger = RGB(184, 32, 55), .bar = RGB(255, 255, 255),
};

static const enum TextId pages[] = {T_HOME, T_RADIO, T_MEDIA, T_SETTINGS};
static const enum Icon nav_icons[] = {HOUSE, RECEIVER, MUSIC, SLIDERS};

enum PhoneIndicator { IDLE, BUSY, ONLINE, WARNING };
static const struct PhoneStatus {
    enum PhoneIndicator indicator;
    enum TextId status, hint, button;
    enum LabAction action;
} phones[] = {
    [LAB_PHONE_READY] = {ONLINE, T_CONNECTED, T_APPS_READY, T_RESUME, LAB_RESUME_PHONE},
    [LAB_PHONE_WAITING] = {BUSY, T_RESUMING, T_WAIT_FRAME, T_NONE, LAB_NONE},
    [LAB_PHONE_RETRY] = {WARNING, T_NO_PICTURE, T_STILL_CONNECTED, T_RETRY, LAB_RESUME_PHONE},
    [LAB_PHONE_UNPLUGGED] = {IDLE, T_DISCONNECTED, T_PLUG_PHONE, T_NONE, LAB_NONE},
    [LAB_PHONE_DETECTING] = {BUSY, T_DETECTING, T_CHECK_PORT, T_NONE, LAB_NONE},
    [LAB_PHONE_CONNECTING] = {BUSY, T_CONNECTING, T_CHECK_PHONE, T_NONE, LAB_NONE},
    [LAB_PHONE_ENDED] = {IDLE, T_SESSION_ENDED, T_RESTART_HINT, T_RESTART, LAB_RELAUNCH_PHONE},
    [LAB_PHONE_INTERRUPTED] = {WARNING, T_INTERRUPTED, T_CHECK_CABLE, T_RESTART, LAB_RELAUNCH_PHONE},
    [LAB_PHONE_STORAGE] = {IDLE, T_USB_DRIVE, T_REMOVE_DRIVE, T_NONE, LAB_NONE},
    [LAB_PHONE_ERROR] = {WARNING, T_UNAVAILABLE, T_RESTART_APP, T_NONE, LAB_NONE},
};

static Color phone_color(void)
{
    switch (phones[ui.phone].indicator) {
    case WARNING:
        return p->caution;
    case IDLE:
        return p->low;
    case ONLINE:
        return p->good;
    default:
        return p->accent;
    }
}

const char *phone_status(void)
{
    return tr(phones[ui.phone].status);
}

const char *phone_hint(void)
{
    return tr(phones[ui.phone].hint);
}

const char *number(char *end, int value)
{
    unsigned magnitude = value < 0 ? 0u - (unsigned)value : (unsigned)value;
    do {
        *--end = '0' + magnitude % 10;
        magnitude /= 10;
    } while (magnitude);
    if (value < 0)
        *--end = '-';
    return end;
}

void lab_reset(void)
{
    ui = (Dashboard){.page = HOME, .phone = LAB_PHONE_UNPLUGGED, .info.battery = -1,
                     .volume = 6, .unmuted = 6, .minutes = -1};
    blue_reset(&ui.bluetooth, BLUE_ABSENT);
    micom_audio(&ui.audio, NULL, 0);
    ui.temperature = TEMP_UNKNOWN << 8;
    vehicle_read(&ui.vehicle, NULL, 0);
}

void lab_set_phone(enum LabPhone phone, unsigned keys, enum LabPlayback playback)
{
    if (ui.phone != phone || (ui.press.action == LAB_PLAY_PAUSE && ui.playback != playback))
        lab_cancel();
    if (phone != LAB_PHONE_STORAGE) {
        if (ui.page == TRACKS || ui.page == VIDEO)
            ui.page = MEDIA;
        if (ui.before_call == TRACKS || ui.before_call == VIDEO)
            ui.before_call = MEDIA;
    }
    ui.phone = (unsigned)phone < sizeof phones / sizeof *phones ? (phone ? phone : LAB_PHONE_UNPLUGGED) : LAB_PHONE_ERROR;
    ui.connected = phone == LAB_PHONE_READY || phone == LAB_PHONE_WAITING || phone == LAB_PHONE_RETRY;
    if (!ui.connected)
        ui.info = (LabPhoneInfo){.battery = -1};
    ui.phone_keys = phone == LAB_PHONE_READY || phone == LAB_PHONE_RETRY ? keys : 0;
    ui.playback = ui.connected && (unsigned)playback <= LAB_PAUSED ? playback : LAB_UNREPORTED;
}

void lab_set_phone_info(const LabPhoneInfo *info)
{
    if (ui.connected) {
        if (ui.info.call != info->call)
            lab_cancel();
        ui.info = *info;
    }
}

static const char *call_status(void)
{
    static const enum TextId labels[] = {
        T_NONE, T_CALL_ACTIVE, T_CALL_HELD, T_NONE,
        T_CALL_INCOMING, T_CONFERENCE, T_MIC_MUTED
    };
    return (unsigned)ui.info.call < sizeof labels / sizeof *labels ? tr(labels[ui.info.call]) : NULL;
}

void lab_set_player(enum LabPlayer player)
{
    ui.player = player;
}

int lab_volume(void) { return ui.volume; }
int lab_silent(void) { return ui.standby || ui.muted; }
int lab_night(void) { return ui.theme ? ui.theme == 2 : (ui.vehicle.flags & MICOM_LIGHTS) != 0; }
int lab_standby(void) { return ui.standby || ui.dark; }

int lab_set_banner(int visible)
{
    if (ui.banner == visible)
        return 0;
    if (ui.press.bounds.y < 88)
        lab_cancel();
    ui.banner = visible;
    return 1;
}

int lab_set_clock(unsigned hours, unsigned minutes)
{
    int now = hours < 24 && minutes < 60 ? (int)(hours * 60 + minutes) : -1;
    if (ui.minutes == now)
        return 0;
    ui.minutes = now;
    return 1;
}

void clock_label(char label[9])
{
    if (ui.minutes < 0) {
        memcpy(label, "--:--", 6);
        return;
    }
    int total = (ui.minutes + ui.clock_offset + 1440) % 1440;
    int h = total / 60, m = total % 60;
    if (ui.twelve) {
        memcpy(label + 5, h < 12 ? " AM" : " PM", 4);
        h = (h + 11) % 12 + 1;
    } else
        label[5] = 0;
    label[0] = '0' + h / 10;
    label[1] = '0' + h % 10;
    label[2] = ':';
    label[3] = '0' + m / 10;
    label[4] = '0' + m % 10;
}

void lab_micom_event(unsigned code, unsigned value)
{
    ui.seen = 1;
    ui.code = code;
    ui.value = value;
    if (code == 0xc9) {
        ui.temperature = value;
    } else if (code == 0x74 && value <= 1)
        ui.muted = value;
    else if (code == 0x70 || code == 0x71) {
        lab_cancel();
        ui.standby = code == 0x70;
        ui.dark = 0;
    }
}

int lab_set_vehicle(const Vehicle *vehicle)
{
    int flags = ui.vehicle.flags;
    int lost = vehicle->flags < 0 && vehicle_outside(ui.temperature) != TEMP_UNKNOWN;
    if (!lost && !memcmp(&ui.vehicle, vehicle, sizeof *vehicle))
        return 0;
    ui.vehicle = *vehicle;
    if (lost)
        ui.temperature = TEMP_UNKNOWN << 8;
    return lost || flags != vehicle->flags || ui.page == VEHICLE || ui.page == SENSORS ||
           ui.page == TRIP || ui.page == ECO;
}

int lab_set_audio(const MicomAudio *a, int enabled, int status)
{
    if (ui.enabled == enabled && ui.status == status && !memcmp(&ui.audio, a, sizeof *a))
        return 0;
    if (a->source != ui.audio.source || a->band != ui.audio.band ||
        (ui.press.action == LAB_RECALL && (memcmp(a->name, ui.audio.name, sizeof a->name) ||
                                           memcmp(a->frequency, ui.audio.frequency, sizeof a->frequency))))
        lab_cancel();
    if (a->source < 0)
        ui.restore = ui.muted = 0;
    if (a->volume > 0)
        ui.restore = a->volume;
    if (a->source != ui.audio.source || a->band != ui.audio.band || a->station.khz != ui.audio.station.khz)
        ui.saving = 0;
    ui.audio = *a;
    ui.enabled = enabled;
    ui.status = status;
    return 1;
}

static int vehicle_page(enum Page page)
{
    return page == VEHICLE || page == TRIP || page == ECO || page == SENSORS;
}

static void go(enum Page page)
{
    lab_cancel();
    if (page == BLUETOOTH || (vehicle_page(page) && !vehicle_page(ui.page)))
        ui.origin = ui.page;
    ui.page = page;
    ui.saving = ui.scroll = 0;
}

void lab_show_radio(void)
{
    go(RADIO);
    ui.dark = 0;
}

typedef struct {
    LabControl control;
    int action, arg;
    enum Icon symbol;
    enum ButtonStyle style;
} Button;
static Button buttons[24];
static int count;

void control(LabRect r, const char *label, int action, int arg, int selected, enum Icon symbol, enum ButtonStyle style)
{
    if (count < (int)(sizeof buttons / sizeof *buttons)) {
        if (action >= LAB_SOURCE && action <= LAB_MORE) {
            AudioCommand test = {.status = ui.status};
            if (!ui.enabled || !audio_request(&test, (LabRequest){action, arg}, &ui.audio, 0))
                action = LAB_NONE;
        }
        unsigned value;
        if (action == LAB_BLUE_COMMAND && !blue_command(&ui.bluetooth, arg, &value))
            action = LAB_NONE;
        buttons[count++] = (Button){{r, label, selected}, action, arg, symbol, style};
    }
}

void icon_button(LabRect r, const char *label, int action, int arg, int selected, enum Icon symbol)
{
    control(r, label, action, arg, selected, symbol, NORMAL);
}

void button(LabRect r, const char *label, int action, int arg, int selected)
{
    icon_button(r, label, action, arg, selected, NONE);
}

static int tab(void)
{
    if (ui.page == CALL)
        return -1;
    if (vehicle_page(ui.page))
        return ui.origin == SETTINGS ? SETTINGS : HOME;
    if (ui.page == TRACKS || ui.page == VIDEO || (ui.page == BLUETOOTH && ui.origin == MEDIA))
        return MEDIA;
    if (ui.page == PRESETS || ui.page == STATIONS)
        return RADIO;
    return ui.page < TABS ? ui.page : SETTINGS;
}

void back_button(void)
{
    int parent = tab();
    if (ui.page == BLUETOOTH && ui.origin == SYSTEM)
        parent = SYSTEM;
    icon_button((LabRect){24, 88, 140, 52}, tr(T_BACK), GO, parent, -1, BACK);
}

int lab_bluetooth_source(void)
{
    return ui.audio.source == 5;
}

int bluetooth_music(void)
{
    return lab_bluetooth_source() && ui.bluetooth.status != BLUE_ABSENT;
}

static void call_layout(void)
{
    enum BlueCall call = ui.bluetooth.call;
    if (call == BLUE_RINGING) {
        icon_button((LabRect){48, 249, 344, 110}, tr(T_ANSWER), LAB_BLUE_COMMAND, BLUE_ANSWER, 1, HANDSET);
        icon_button((LabRect){408, 249, 344, 110}, tr(T_REJECT), LAB_BLUE_COMMAND, BLUE_REJECT, -1, HANGUP);
    } else if (call == BLUE_DIALING || call == BLUE_TALKING) {
        icon_button((LabRect){48, 249, 704, 110}, tr(T_HANG_UP), LAB_BLUE_COMMAND, BLUE_HANGUP, -1, HANGUP);
    }
}

static void layout(void)
{
    count = 0;
    if (lab_standby()) {
        if (!ui.standby)
            button((LabRect){0, 0, LAB_WIDTH, LAB_HEIGHT}, tr(T_WAKE), DARK, 0, -1);
        return;
    }
    for (int i = 0; i < TABS; i++)
        control((LabRect){12 + 194 * i, 399, 194, 77}, tr(pages[i]), i == RADIO ? OPEN_RADIO : GO,
                    i, tab() == i, nav_icons[i], TAB);
    const struct PhoneStatus *phone = &phones[ui.phone];
#ifdef MEDIANAV_PREVIEW
    if (ui.banner)
        button((LabRect){700, 16, 80, 60}, "LG", LAB_QUIT, 0, -1);
    else
        icon_button((LabRect){644, 14, 132, 60}, "LG", LAB_QUIT, 0, -1, BACK);
#endif
    if (!ui.banner) {
#ifndef MEDIANAV_PREVIEW
        icon_button((LabRect){644, 14, 132, 60}, tr(T_STANDBY), DARK, 1, -1, POWER);
#endif
        if (ui.bluetooth.call) {
            if (ui.page != CALL)
                icon_button((LabRect){432, 14, 200, 60}, tr(T_CALL), GO, CALL, 1, HANDSET);
        } else if (phone->action) {
            const char *call = call_status();
            icon_button((LabRect){432, 14, 200, 60}, call ? call : tr(phone->button),
                        phone->action, 0, 1, call ? HANDSET : PHONE);
        }
    }
    switch (ui.page) {
    case HOME:
        control((LabRect){24, 88, 370, 224}, tr(T_RADIO_FM), OPEN_RADIO, 0, -1, NONE, AREA);
        if (phone->action)
            control((LabRect){406, 88, 370, 224}, "Android Auto", phone->action, 0, -1, NONE, AREA);
        control((LabRect){24, 324, 752, 59}, tr(T_VEHICLE), GO, VEHICLE, -1, NONE, AREA);
        break;
    case VEHICLE:
    case SENSORS:
    case TRIP:
    case ECO:
        vehicle_layout();
        break;
    case RADIO:
    case PRESETS:
    case STATIONS:
        radio_layout();
        break;
    case MEDIA:
    case TRACKS:
    case VIDEO:
        media_layout();
        break;
    case CALL:
        call_layout();
        break;
    default:
        settings_layout();
        break;
    }
}

int lab_control(int index, LabControl *control)
{
    layout();
    if ((unsigned)index >= (unsigned)count)
        return 0;
    *control = buttons[index].control;
    return 1;
}

static LabRequest activate(int action, int arg)
{
    switch (action) {
    case GO: go(arg); break;
    case OPEN_RADIO:
        go(RADIO);
        if (ui.enabled && ui.status != 1 && ui.audio.source >= 0 &&
            (ui.audio.source != 0 || ui.audio.band != 0))
            return (LabRequest){LAB_SOURCE, SRC_FM};
        break;
    case DARK: ui.dark = arg; break;
    case THEME: ui.theme = arg; break;
    case LANGUAGE: ui.language = arg; break;
    case CLOCK_FORMAT: ui.twelve = arg; break;
    case CLOCK_ADJUST: ui.clock_offset = (ui.clock_offset + arg + 1440) % 1440; break;
    case SAVE_MODE: ui.saving = !ui.saving; break;
    case SCROLL: ui.scroll = arg; break;
    case GAIN: ui.volume += arg; break;
    case PHONE_MUTE: ui.volume = ui.volume ? 0 : ui.unmuted; break;
    case VIDEO_FORMAT: ui.mkv = arg; ui.player = LAB_USB_READY; break;
    case LAB_SOURCE:
        if (arg == SRC_BLUETOOTH)
            go(MEDIA);
        return (LabRequest){LAB_SOURCE, arg};
    case LAB_STORE:
        ui.saving = 0;
        return (LabRequest){LAB_STORE, arg};
    case LAB_RECALL:
        go(RADIO);
        return (LabRequest){LAB_RECALL, arg};
    case LAB_USB_TRACK:
        go(MEDIA);
        return (LabRequest){LAB_USB_TRACK, arg};
    default:
        return (LabRequest){action, action ? arg : 0};
    }
    if (ui.volume)
        ui.unmuted = ui.volume;
    return (LabRequest){0};
}

static int inside(LabRect r, int x, int y)
{
    return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

int lab_cancel(void)
{
    int active = ui.press.action != LAB_NONE;
    ui.press.action = LAB_NONE;
    return active;
}

int lab_press(int x, int y)
{
    int changed = lab_cancel();
    layout();
    for (int i = 0; i < count; ++i) {
        const Button *b = buttons + i;
        if (b->action && inside(b->control.bounds, x, y)) {
            ui.press.bounds = b->control.bounds;
            ui.press.action = b->action;
            ui.press.arg = b->arg;
            return 1;
        }
    }
    return changed;
}

int lab_move(int x, int y)
{
    return !inside(ui.press.bounds, x, y) && lab_cancel();
}

/* Never transfer a press to a new control when the layout or availability changes. */
static int pressed_button(void)
{
    for (int i = 0; i < count; ++i) {
        const Button *b = buttons + i;
        if (b->action == ui.press.action && b->arg == ui.press.arg &&
            !memcmp(&b->control.bounds, &ui.press.bounds, sizeof(LabRect)))
            return 1;
    }
    return 0;
}

LabRequest lab_release(int x, int y)
{
    if (!ui.press.action)
        return (LabRequest){0};
    layout();
    int action = ui.press.action;
    int valid = inside(ui.press.bounds, x, y) && pressed_button();
    lab_cancel();
    return valid ? activate(action, ui.press.arg) : (LabRequest){0};
}

LabRequest lab_key(unsigned key, int projected)
{
    /* MicomManager already owns the physical volume, mute and power keys. */
    if (lab_standby())
        return (LabRequest){0};
    if ((key == 10 || key == 11) && (ui.phone_keys & (1u << (LAB_VOICE - LAB_PREVIOUS))) &&
        !lab_bluetooth_call() && !ui.info.call)
        return (LabRequest){LAB_VOICE, key == 11};
    if (key == 6 || key == 7) {
        if (lab_bluetooth_call() || ui.info.call)
            return (LabRequest){0};
        int step = key == 6 ? 1 : -1;
        if (bluetooth_music())
            return (LabRequest){LAB_BLUE_COMMAND, key == 6 ? BLUE_NEXT : BLUE_PREVIOUS};
        int radio = ui.enabled && ui.audio.source == 0;
        if (projected ? !radio || ui.playback == LAB_PLAYING : ui.connected && ui.page == MEDIA) {
            int slot = key == 6 ? 2 : 0;
            if (projected || (ui.phone_keys & (1u << slot)))
                return (LabRequest){LAB_PREVIOUS + slot, 0};
        } else if (lab_usb_route() == USB_ROUTED && ui.usb.count)
            return (LabRequest){LAB_USB_SKIP, step};
        else if (radio) {
            if (!projected && (ui.page == PRESETS || ui.page == STATIONS)) {
                int presets = ui.page == PRESETS;
                int base = presets ? 0 : RADIO_PRESETS;
                int n = presets ? RADIO_PRESETS : RADIO_LIST;
                int current = presets ? ui.audio.preset : ui.audio.listed;
                int index = current == -1 && step == -1 ? 0 : current;
                for (int i = 0; i < n; ++i) {
                    index = (index + step + n) % n;
                    if (index != current && ui.audio.name[base + index][0]) {
                        lab_cancel();
                        if (!presets)
                            ui.scroll = index / 9;
                        return (LabRequest){LAB_RECALL, base + index};
                    }
                }
            } else
                return (LabRequest){LAB_SEEK, step};
        }
    }
    if (projected)
        return (LabRequest){0};
    if (key == 5 && !ui.audio.source)
        go(ui.page == RADIO ? STATIONS : ui.page == STATIONS ? PRESETS : RADIO);
    else if (key == 3 && ui.enabled && ui.audio.source >= 0) {
        int source = !ui.audio.source ? (ui.audio.band ? SRC_AUX : SRC_AM) :
                     ui.audio.source == 1 ? SRC_USB :
                     ui.audio.source == 2 && ui.bluetooth.remote == 1 ? SRC_BLUETOOTH : SRC_FM;
        go(source == SRC_BLUETOOTH ? MEDIA : RADIO);
        return (LabRequest){LAB_SOURCE, source};
    } else if (key == 8)
        return activate(OPEN_RADIO, 0);
    else if (key == 9)
        go(MEDIA);
    else if (key == 0 && phones[ui.phone].action == LAB_RESUME_PHONE)
        return (LabRequest){LAB_RESUME_PHONE, 0};
    return (LabRequest){0};
}

static void header(void)
{
    fill((LabRect){0, 395, LAB_WIDTH, 85}, p->bar);
    fill((LabRect){0, 395, LAB_WIDTH, 1}, p->edge);
    if (ui.banner) {
        vehicle_banner();
        return;
    }
    int section = tab();
    int car = vehicle_page(ui.page);
    const char *name = car ? tr(T_VEHICLE) : ui.page == CALL ? tr(T_PHONE) :
                       ui.page == BLUETOOTH ? tr(T_BLUETOOTH) : section == HOME ? "Media Nav" : tr(pages[section]);
    enum Icon symbol = car ? CAR : ui.page == CALL ? HANDSET : ui.page == BLUETOOTH ? BT :
                       section == HOME ? MARK : nav_icons[section];
    round_fill((LabRect){24, 19, 50, 50}, 15, p->accent);
    icon(symbol, 49, 44, p->on_accent);
    if (ui.page == TRIP || ui.page == ECO) {
        text(88, 40, TITLE, name, p->ink);
        text(88, 64, CAPTION, tr(T_UNDATED_TRIP), p->low);
    } else if (text_width(TITLE, name) > 136)
        text(88, 50, BUTTON, name, p->ink);
    else
        text(88, 53, TITLE, name, p->ink);

    char time[9], digits[12] = "";
    clock_label(time);
    centered((LabRect){224, 16, 116, 56}, ui.twelve ? BUTTON : TITLE, time, p->ink);
    if ((unsigned)ui.info.battery <= 100) {
        digits[10] = '%';
        Color color = ui.info.battery < 15 ? p->caution : p->low;
        round_fill((LabRect){344, 36, 23, 16}, 4, color);
        fill((LabRect){367, 41, 2, 6}, color);
        fill((LabRect){346, 38, 19, 12}, p->base);
        fill((LabRect){348, 40, 15 * ui.info.battery / 100, 8}, color);
        text(376, 50, BUTTON, number(digits + 10, ui.info.battery), color);
    } else if (ui.audio.volume >= 0) {
        int mute = ui.muted || !ui.audio.volume;
        icon(mute ? MUTE : SPEAKER, 360, 44, mute ? p->caution : p->low);
        text(381, 50, BUTTON, number(digits + 11, ui.audio.volume), p->low);
    }
    if (!phones[ui.phone].action && !lab_bluetooth_call()) {
        int usb = ui.phone == LAB_PHONE_STORAGE;
        fill((LabRect){432, 26, 1, 36}, p->edge);
        icon(usb ? USB : PHONE, 459, 44, phone_color());
        text(482, 39, CAPTION, usb ? tr(T_USB_PORT) : "Android Auto", p->low);
        text(482, 61, BUTTON, phone_status(), phone_color());
    }
}

static void home(void)
{
    const struct PhoneStatus *phone = phones + ui.phone;
    const RadioStation *station = &ui.audio.station;
    Color blue = p == &day ? p->accent : RGB(22, 56, 110);
    Color wave = p == &day ? RGB(80, 139, 237) : RGB(45, 93, 159);
    Color white = RGB(248, 252, 255);
    /* A fixed illustration of a waveform, independent of the audio stream. */
    static const unsigned char heights[] = {
        8, 12, 24, 16, 32, 46, 28, 16, 40, 54, 72, 48, 28, 14, 24, 42, 30, 18, 8
    };
    round_fill((LabRect){24, 88, 370, 224}, 22, blue);
    for (unsigned i = 0; i < sizeof heights; ++i)
        round_fill((LabRect){182 + 10 * (int)i, 139 - heights[i] / 2, 6, heights[i]}, 3, wave);
    round_fill((LabRect){46, 108, 54, 54}, 16, p == &day ? white : p->accent);
    icon(RECEIVER, 73, 135, blue);
    text(46, 215, DISPLAY, tr(T_RADIO_FM), white);
    if (!ui.audio.source && !ui.audio.band && station->khz) {
        char frequency[RADIO_LABEL];
        radio_frequency(frequency, station->khz, decimal_separator());
        text(48, 248, BUTTON, frequency, white);
        if (station->ps[0]) {
            int x = 64 + text_width(BUTTON, frequency);
            disk(x, 242, 2, white);
            text(x + 16, 248, BUTTON, station->ps, white);
        }
    } else
        text(48, 248, BODY, tr(T_STATIONS_PRESETS), white);
    text(48, 288, BUTTON, tr(T_OPEN_RADIO), white);
    icon(RIGHT, 355, 281, white);

    round_fill((LabRect){406, 88, 370, 224}, 22, p->surface);
    round_fill((LabRect){428, 108, 54, 54}, 16, p->tint);
    icon(PHONE, 455, 135, p->accent);
    disk(508, 135, 4, phone_color());
    text(522, 141, BUTTON, phone_status(), phone_color());
    text(428, 215, DISPLAY, "Android Auto", p->ink);
    const char *call = call_status();
    fit_text(430, 248, 324, BODY, call ? call : phone_hint(), p->low);
    if (phone->action) {
        text(430, 288, BUTTON, tr(phone->button), p->accent);
        icon(RIGHT, 737, 281, p->accent);
    }
    vehicle_strip();
}

static void call_draw(void)
{
    static const enum TextId titles[] = {T_CALL_ENDED, T_CALL_INCOMING, T_CALL_OUTGOING, T_CALL_ACTIVE};
    panel((LabRect){24, 88, 752, 295});
    captioned((LabRect){24, 107, 752, 34}, BT, BUTTON, tr(T_BLUETOOTH), p->accent);
    centered((LabRect){24, 143, 752, 60}, DISPLAY, tr(titles[ui.bluetooth.call]), p->ink);
    if (ui.bluetooth.call == BLUE_TALKING)
        centered((LabRect){24, 203, 752, 32}, BODY, tr(ui.bluetooth.car_audio < 0 ?
                 T_CONNECTING_AUDIO : ui.bluetooth.car_audio == 0 ? T_AUDIO_PHONE : T_AUDIO_CAR), p->low);
}

static void draw_button(int index)
{
    const Button *b = buttons + index;
    LabRect r = b->control.bounds;
    int selected = b->control.selected == 1;
    const char *label = b->control.label;
    if (b->style == TAB) {
        if (selected)
            round_fill((LabRect){r.x + 4, r.y + 7, r.width - 8, r.height - 14}, 18, p->tint);
        captioned(r, b->symbol, BUTTON, label, selected ? p->accent : p->low);
        if (selected)
            round_fill((LabRect){r.x + 74, 395, 46, 4}, 2, p->accent);
        return;
    }
    if (b->style == AREA)
        return; /* The page draws the entire touch surface. */
    if (b->style == MENU) {
        panel(r);
        round_fill((LabRect){r.x + 16, r.y + 16, 48, 48}, 14, p->tint);
        icon(b->symbol, r.x + 40, r.y + 40, p->accent);
        if (selected) {
            disk(r.x + r.width - 29, r.y + 31, 16, p->accent);
            icon(CHECK, r.x + r.width - 29, r.y + 31, p->on_accent);
        } else if (b->action == GO)
            icon(FORWARD, r.x + r.width - 24, r.y + 40, p->low);
        text(r.x + 16, r.y + r.height - 26, BUTTON, label, selected ? p->accent : p->ink);
        return;
    }

    int disabled = !b->action && !selected;
    Color ink = selected ? p->on_accent : disabled ? p->disabled : p->ink;
    Color bg = selected ? p->accent : disabled ? p->base : p->raised;
    if (!disabled && !selected && (r.y < 150 || b->style == TRACK || b->style == SLOT || b->style == STATION))
        bg = p->surface;
    int held = ui.press.action && inside(ui.press.bounds, r.x, r.y);
    if (b->action == LAB_BLUE_COMMAND && ui.page == CALL) {
        Color color = b->arg == BLUE_ANSWER ? p->good : p->danger;
        if (held)
            round_fill((LabRect){r.x - 4, r.y - 4, r.width + 8, r.height + 8}, 18, color);
        bg = held ? p->surface : color;
        ink = held ? color : p->on_accent;
    } else if (held) {
        bg = selected ? p->tint : p->accent;
        ink = selected ? p->accent : p->on_accent;
    }
    if (disabled) {
        round_fill(r, 14, p->edge);
        round_fill((LabRect){r.x + 1, r.y + 1, r.width - 2, r.height - 2}, 13, bg);
    } else
        round_fill(r, 14, bg);
    if (b->style == TRACK) {
        char track[12] = "";
        Color marker = selected || held ? ink : disabled ? p->disabled : p->accent;
        if (selected)
            icon(MUSIC, r.x + 26, r.y + r.height / 2, ink);
        else
            centered((LabRect){r.x, r.y, 52, r.height}, BUTTON, number(track + 11, b->arg + 1), marker);
        fit_text(r.x + 52, r.y + r.height / 2 + 6, r.width - 66, BUTTON, label, ink);
        return;
    }
    if (b->style == SLOT) {
        char slot[12] = "";
        text(r.x + 12, r.y + 20, CAPTION, number(slot + 11, b->arg + 1), selected || held ? ink : p->low);
        r.y += 14;
        r.height -= 14;
    }
    if (b->style == STATION && ui.audio.frequency[b->arg - RADIO_PRESETS][0] && ui.audio.name[b->arg][0]) {
        centered((LabRect){r.x, r.y + 35, r.width, 30}, BODY,
                 ui.audio.frequency[b->arg - RADIO_PRESETS], selected || held ? ink : p->low);
        r.y += 6;
        r.height = 32;
    }
    enum Font size = ui.page == CALL && b->action == LAB_BLUE_COMMAND ? TITLE : BUTTON;
    if (b->style == SYMBOL)
        label = "";
    captioned(r, b->symbol, size, label, ink);
}

void lab_draw(unsigned short *pixels)
{
    p = lab_night() ? &night : &day;
    raster_begin(pixels);
    if (lab_standby()) {
        char time[9];
        clock_label(time);
        fill((LabRect){0, 0, LAB_WIDTH, LAB_HEIGHT}, night.base);
        if (ui.press.action == DARK)
            disk(400, 150, 26, night.tint);
        icon(POWER, 400, 150, ui.press.action == DARK ? night.accent : night.low);
        centered((LabRect){24, 175, 752, 92}, DISPLAY, time, night.ink);
        centered((LabRect){24, 268, 752, 48}, BODY, tr(ui.standby ? T_STANDBY_ACTIVE : T_TAP_TO_RETURN), night.low);
        return;
    }
    fill((LabRect){0, 0, LAB_WIDTH, 395}, p->base);
    layout();
    header();
    if (ui.press.action && !pressed_button())
        lab_cancel();
    if (ui.press.action) {
        LabRect r = ui.press.bounds;
        round_fill((LabRect){r.x - 3, r.y - 3, r.width + 6, r.height + 6}, 18, p->accent);
        round_fill((LabRect){r.x - 1, r.y - 1, r.width + 2, r.height + 2}, 16, p->base);
    }
    switch (ui.page) {
    case HOME: home(); break;
    case VEHICLE:
    case SENSORS:
    case TRIP:
    case ECO: vehicle_draw(); break;
    case RADIO:
    case PRESETS:
    case STATIONS: radio_draw(); break;
    case MEDIA:
    case TRACKS:
    case VIDEO: media_draw(); break;
    case CALL: call_draw(); break;
    default: settings_draw(); break;
    }
    for (int i = 0; i < count; ++i)
        draw_button(i);
}

char *append(char *out, const char *part)
{
    while (*part)
        *out++ = *part++;
    *out = 0;
    return out;
}

char *append_number(char *out, int value)
{
    char digits[12];
    digits[11] = 0;
    return append(out, number(digits + 11, value));
}

char *append_two(char *out, int value)
{
    if (value < 10)
        out = append(out, "0");
    return append_number(out, value);
}
