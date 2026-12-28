/* SPDX-License-Identifier: MIT */
#include <string.h>
#include "view.h"
#include "audio.h"

Dashboard ui;
const Palette *p;

enum Icon { HOUSE, RECEIVER, PLAYER, SUN, SPEAKER, PAUSE, RIGHT, MARK };
static const Palette night = {
    RGB(12, 21, 28), RGB(22, 38, 49), RGB(32, 52, 65), RGB(50, 72, 83),
    RGB(245, 249, 250), RGB(172, 194, 203), RGB(111, 240, 204), RGB(37, 70, 72),
    RGB(10, 39, 37), RGB(255, 195, 106),
};
static const Palette day = {
    RGB(230, 238, 241), RGB(251, 253, 253), RGB(231, 240, 243), RGB(198, 215, 221),
    RGB(21, 42, 52), RGB(63, 88, 100), RGB(12, 100, 84), RGB(218, 237, 232),
    RGB(255, 255, 255), RGB(149, 77, 9),
};

static const char *const pages[] = {"Accueil", "Radio", "Médias", "Réglages"};
static const enum Icon nav_icons[] = {HOUSE, RECEIVER, PLAYER, SUN};

enum PhoneIndicator { IDLE, BUSY, ONLINE, WARNING };
static const struct PhoneStatus {
    enum PhoneIndicator indicator;
    const char *status, *hint, *button;
    enum LabAction action;
} phones[] = {
    [LAB_PHONE_READY] = {ONLINE, "Connecté", "Vos applications sont disponibles.", "Reprendre", LAB_RESUME_PHONE},
    [LAB_PHONE_WAITING] = {BUSY, "Reprise...", "En attente de la première image.", 0, LAB_NONE},
    [LAB_PHONE_RETRY] = {WARNING, "Sans image", "Le téléphone reste connecté.", "Réessayer", LAB_RESUME_PHONE},
    [LAB_PHONE_UNPLUGGED] = {IDLE, "Déconnecté", "Branchez votre téléphone en USB.", 0, LAB_NONE},
    [LAB_PHONE_DETECTING] = {BUSY, "Détection...", "Vérification du port USB en cours.", 0, LAB_NONE},
    [LAB_PHONE_CONNECTING] = {BUSY, "Connexion...", "Vérifiez votre téléphone.", 0, LAB_NONE},
    [LAB_PHONE_ENDED] = {IDLE, "Session finie", "Relancez sans retirer le câble.", "Relancer", LAB_RELAUNCH_PHONE},
    [LAB_PHONE_INTERRUPTED] = {WARNING, "Interrompu", "Vérifiez le téléphone et le câble.", "Relancer", LAB_RELAUNCH_PHONE},
    [LAB_PHONE_STORAGE] = {IDLE, "Clé USB", "Retirez la clé pour libérer le port.", 0, LAB_NONE},
    [LAB_PHONE_ERROR] = {WARNING, "Indisponible", "Redémarrez l'application.", 0, LAB_NONE},
};

static void icon(enum Icon symbol, int x, int y, Color color)
{
    switch (symbol) {
    case HOUSE:
        line(x - 10, y, x, y - 9, 2, color);
        line(x, y - 9, x + 10, y, 2, color);
        line(x - 7, y, x - 7, y + 8, 2, color);
        line(x + 7, y, x + 7, y + 8, 2, color);
        line(x - 7, y + 8, x + 7, y + 8, 2, color);
        break;
    case RECEIVER:
        line(x - 8, y - 4, x + 6, y - 10, 2, color);
        line(x - 10, y - 3, x + 10, y - 3, 2, color);
        line(x - 10, y + 8, x + 10, y + 8, 2, color);
        line(x - 10, y - 3, x - 10, y + 8, 2, color);
        line(x + 10, y - 3, x + 10, y + 8, 2, color);
        line(x + 1, y + 2, x + 6, y + 2, 2, color);
        disk(x - 5, y + 2, 2, color);
        break;
    case PLAYER:
        ring(x, y, 11, 2, color);
        line(x - 3, y - 4, x - 3, y + 4, 2, color);
        line(x - 3, y - 4, x + 4, y, 2, color);
        line(x - 3, y + 4, x + 4, y, 2, color);
        break;
    case SUN:
        ring(x, y, 6, 2, color);
        line(x, y - 11, x, y - 9, 2, color);
        line(x, y + 9, x, y + 11, 2, color);
        line(x - 11, y, x - 9, y, 2, color);
        line(x + 9, y, x + 11, y, 2, color);
        line(x - 8, y - 8, x - 7, y - 7, 2, color);
        line(x + 8, y + 8, x + 7, y + 7, 2, color);
        line(x - 8, y + 8, x - 7, y + 7, 2, color);
        line(x + 8, y - 8, x + 7, y - 7, 2, color);
        break;
    case SPEAKER:
        line(x - 10, y - 4, x - 6, y - 4, 2, color);
        line(x - 10, y + 4, x - 6, y + 4, 2, color);
        line(x - 10, y - 4, x - 10, y + 4, 2, color);
        line(x - 6, y - 4, x, y - 9, 2, color);
        line(x - 6, y + 4, x, y + 9, 2, color);
        line(x, y - 9, x, y + 9, 2, color);
        line(x + 5, y - 5, x + 9, y - 2, 2, color);
        line(x + 9, y - 2, x + 9, y + 2, 2, color);
        line(x + 9, y + 2, x + 5, y + 5, 2, color);
        break;
    case PAUSE:
        ring(x, y, 11, 2, color);
        line(x - 3, y - 4, x - 3, y + 4, 2, color);
        line(x + 3, y - 4, x + 3, y + 4, 2, color);
        break;
    case RIGHT:
        line(x - 8, y, x + 7, y, 2, color);
        line(x + 2, y - 5, x + 7, y, 2, color);
        line(x + 2, y + 5, x + 7, y, 2, color);
        break;
    case MARK:
        round_fill((LabRect){x - 11, y + 1, 5, 8}, 2, color);
        round_fill((LabRect){x - 2, y - 4, 5, 13}, 2, color);
        round_fill((LabRect){x + 7, y - 9, 5, 18}, 2, color);
        break;
    }
}

void panel(LabRect r)
{
    round_fill(r, 18, p->edge);
    round_fill((LabRect){r.x + 1, r.y + 1, r.width - 2, r.height - 2}, 17, p->surface);
}

static Color phone_color(void)
{
    switch (phones[ui.phone].indicator) {
    case WARNING:
        return p->caution;
    case IDLE:
        return p->low;
    default:
        return p->accent;
    }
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
    trip_read(&ui.trip, NULL, 0);
}

void lab_set_phone(enum LabPhone phone, unsigned keys, enum LabPlayback playback)
{
    if (phone != LAB_PHONE_STORAGE && (ui.page == TRACKS || ui.page == VIDEO))
        ui.page = MEDIA;
    ui.phone = (unsigned)phone < sizeof phones / sizeof *phones ? (phone ? phone : LAB_PHONE_UNPLUGGED) : LAB_PHONE_ERROR;
    ui.connected = phone == LAB_PHONE_READY || phone == LAB_PHONE_WAITING || phone == LAB_PHONE_RETRY;
    if (!ui.connected)
        ui.info = (LabPhoneInfo){.battery = -1};
    ui.phone_keys = phone == LAB_PHONE_READY || phone == LAB_PHONE_RETRY ? keys : 0;
    ui.playback = ui.connected && (unsigned)playback <= LAB_PAUSED ? playback : LAB_UNREPORTED;
}

void lab_set_phone_info(const LabPhoneInfo *info)
{
    if (ui.connected)
        ui.info = *info;
}

static const char *call_status(void)
{
    static const char *const labels[] = {
        NULL, "Appel en cours", "Appel en attente", NULL,
        "Appel entrant", "Conférence", "Micro coupé"
    };
    return (unsigned)ui.info.call < sizeof labels / sizeof *labels ? labels[ui.info.call] : NULL;
}

void lab_set_player(enum LabPlayer player)
{
    ui.player = player;
}

int lab_volume(void) { return ui.volume; }
int lab_silent(void) { return ui.standby || ui.muted; }
int lab_night(void) { return ui.theme ? ui.theme == 2 : ui.lights != 1; }
int lab_standby(void) { return ui.standby || ui.dark; }

int lab_set_lights(int on)
{
    if (on < 0 || ui.lights == 1 + !!on)
        return 0;
    ui.lights = 1 + !!on;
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
        ui.has_temperature = 1;
        ui.temperature = value;
    } else if (code == 0x74 && value <= 1)
        ui.muted = value;
    else if (code == 0x70 || code == 0x71) {
        ui.standby = code == 0x70;
        ui.dark = 0;
    }
}

int lab_set_trip(const Trip *trip)
{
    if (!memcmp(&ui.trip, trip, sizeof *trip))
        return 0;
    ui.trip = *trip;
    return ui.page == TRIP || ui.page == ECO;
}

int lab_set_audio(const MicomAudio *a, int enabled, int status)
{
    if (ui.enabled == enabled && ui.status == status && !memcmp(&ui.audio, a, sizeof *a))
        return 0;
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

static void go(enum Page page)
{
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
} Button;
static Button buttons[24];
static int count;

void button(LabRect r, const char *label, int action, int arg, int selected)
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
        buttons[count++] = (Button){{r, label, selected}, action, arg};
    }
}

static int tab(void)
{
    if (ui.page == CALL)
        return -1;
    if (ui.page == TRACKS || ui.page == VIDEO)
        return MEDIA;
    if (ui.page == PRESETS || ui.page == STATIONS)
        return RADIO;
    return ui.page < TABS ? ui.page : SETTINGS;
}

static int video(void)
{
    return !ui.connected && ui.player != LAB_NO_PLAYER;
}

int lab_bluetooth_source(void)
{
    return ui.audio.source == 5;
}

static int bluetooth_music(void)
{
    return lab_bluetooth_source() && ui.bluetooth.status != BLUE_ABSENT;
}

static void call_layout(void)
{
    enum BlueCall call = ui.bluetooth.call;
    if (call == BLUE_RINGING) {
        button((LabRect){44, 236, 346, 112}, "Répondre", LAB_BLUE_COMMAND, BLUE_ANSWER, 1);
        button((LabRect){410, 236, 346, 112}, "Refuser", LAB_BLUE_COMMAND, BLUE_REJECT, -1);
    } else if (call == BLUE_DIALING || call == BLUE_TALKING) {
        button((LabRect){44, 236, 712, 112}, "Raccrocher", LAB_BLUE_COMMAND, BLUE_HANGUP, 1);
    }
}

static void media_layout(void)
{
    if (bluetooth_music()) {
        button((LabRect){44, 236, 204, 112}, "Précédent", LAB_BLUE_COMMAND, BLUE_PREVIOUS, -1);
        button((LabRect){258, 236, 284, 112}, "Lecture / pause", LAB_BLUE_COMMAND, BLUE_TOGGLE, 1);
        button((LabRect){552, 236, 204, 112}, "Suivant", LAB_BLUE_COMMAND, BLUE_NEXT, -1);
        return;
    }
    if (ui.phone == LAB_PHONE_STORAGE && ui.page != VIDEO)
        return usb_layout();
    if (video()) {
        if (ui.page == VIDEO)
            button((LabRect){315, 106, 157, 52}, "Musique", GO, MEDIA, -1);
        button((LabRect){46, 276, 197, 66}, "Lire la vidéo", ui.mkv ? LAB_PLAY_MKV : LAB_PLAY_AVI, 0, 1);
        button((LabRect){536, 276, 104, 66}, "AVI", VIDEO_FORMAT, 0, !ui.mkv);
        button((LabRect){650, 276, 104, 66}, "MKV", VIDEO_FORMAT, 1, ui.mkv);
        return;
    }
    if (ui.connected) {
        static const char *const labels[] = {"Précédent", "Lecture / pause", "Suivant"};
        for (int i = 0; i < 3; i++)
            if (ui.phone_keys & (1u << i))
                button((LabRect){46 + 132 * i + (i == 2 ? 43 : 0), 276, i == 1 ? 167 : 124, 66},
                       labels[i], LAB_PREVIOUS + i, 0, i == 1);
        if (ui.phone_keys & 8)
            button((LabRect){310, 112, 166, 52}, "Navigation", LAB_NAVIGATION, 0, -1);
        button((LabRect){636, 164, 118, 54}, ui.volume ? "Couper" : "Rétablir", PHONE_MUTE, 0, !ui.volume);
    }
    button((LabRect){536, 276, 104, 66}, "-", ui.volume ? GAIN : LAB_NONE, -1, -1);
    button((LabRect){650, 276, 104, 66}, "+", ui.volume < 10 ? GAIN : LAB_NONE, 1, -1);
}

static void layout(void)
{
    count = 0;
    if (lab_standby()) {
        if (!ui.standby)
            button((LabRect){0, 0, LAB_WIDTH, LAB_HEIGHT}, "Réveiller", DARK, 0, -1);
        return;
    }
    for (int i = 0; i < TABS; i++)
        button((LabRect){30 + 188 * i, 397, 176, 54}, pages[i], i == RADIO ? OPEN_RADIO : GO, i, tab() == i);
    button((LabRect){652, 19, 124, 54}, "Veille", DARK, 1, -1);
    const struct PhoneStatus *phone = &phones[ui.phone];
    if (ui.bluetooth.call) {
        if (ui.page != CALL)
            button((LabRect){435, 19, 198, 54}, "Appel", GO, CALL, 1);
    } else if (phone->action)
        button((LabRect){435, 19, 198, 54}, call_status() ? call_status() : phone->button, phone->action, 0, 1);
    switch (ui.page) {
    case HOME:
        button((LabRect){24, 94, 368, 220}, "Radio FM", OPEN_RADIO, 0, -1);
        if (phone->action)
            button((LabRect){408, 94, 368, 220}, "Android Auto", phone->action, 0, -1);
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

LabRequest lab_tap(int x, int y)
{
    layout();
    for (int i = 0; i < count; ++i) {
        LabRect r = buttons[i].control.bounds;
        if (x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height)
            return activate(buttons[i].action, buttons[i].arg);
    }
    return (LabRequest){0};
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

void centered(LabRect r, enum Font face, const char *label, Color ink)
{
    int width = text_width(face, label);
    if (width > r.width - 8) {
        face = CAPTION;
        width = text_width(face, label);
    }
    int baseline = r.y + r.height / 2 + (face == DISPLAY ? 16 : face == TITLE ? 10 : 6);
    if (width > r.width - 8)
        text_line(r.x + 4, baseline, r.width - 8, face, label, ink);
    else
        text(r.x + (r.width - width) / 2, baseline, face, label, ink);
}

static void header(void)
{
    char time[9];
    clock_label(time);
    round_fill((LabRect){24, 21, 49, 49}, 13, p->tint);
    icon(MARK, 48, 45, p->accent);
    text(89, 44, TITLE, "Media Nav", p->ink);
    text(90, 68, BODY, "Android Auto", p->low);
    disk(211, 62, 4, phone_color());
    text(225, 68, BUTTON, phones[ui.phone].status, phone_color());
    centered((LabRect){263, 16, 161, 33}, ui.twelve ? BUTTON : TITLE, time, p->ink);
    if ((unsigned)ui.info.battery <= 100) {
        char level[12] = {0};
        level[10] = '%';
        centered((LabRect){350, 50, 79, 24}, BUTTON, number(level + 10, ui.info.battery),
                 ui.info.battery < 15 ? p->caution : p->low);
    }
    panel((LabRect){24, 391, 752, 67});
}

static void media_draw(void)
{
    if (bluetooth_music()) {
        panel((LabRect){24, 94, 752, 274});
        text(46, 128, CAPTION, "AUDIO BLUETOOTH", p->accent);
        text(46, 180, DISPLAY, "Musique du téléphone", p->ink);
        text(47, 216, BODY, ui.bluetooth.remote == 1 ? "Lecteur connecté." :
             "Aucun lecteur Bluetooth connecté.", p->low);
        return;
    }
    if (ui.phone == LAB_PHONE_STORAGE && ui.page != VIDEO)
        return usb_draw();
    panel((LabRect){24, 94, 474, 274});
    panel((LabRect){514, 94, 262, 274});
    if (video()) {
        text(46, 128, CAPTION, "MÉDIAS", p->accent);
        text(46, 192, DISPLAY, "Vidéo USB", p->ink);
        text(47, 229, BODY, ui.player == LAB_USB_MISSING ? "Vidéo USB introuvable." :
                            ui.player == LAB_PLAYER_ERROR ? "Échec de la lecture." :
                            "Fichier à la racine de la clé.", p->low);
        text(536, 128, CAPTION, "FICHIER SUR LA CLÉ", p->accent);
        text(536, 172, TITLE, ui.mkv ? "video.mkv" : "video.avi", p->ink);
        return;
    }
    text(46, 128, CAPTION, "MÉDIAS DU TÉLÉPHONE", p->accent);
    if (ui.info.title[0] || ui.info.artist[0]) {
        text_line(46, 191, 427, TITLE, ui.info.title[0] ? ui.info.title : "Android Auto", p->ink);
        text_line(47, 219, 427, BODY, ui.info.artist, p->low);
    } else
        text(46, 209, DISPLAY, "Android Auto", p->ink);
    text(47, 248, BODY, !ui.connected ? phones[ui.phone].hint : ui.phone == LAB_PHONE_WAITING ?
         "Reprise en cours..." : ui.playback == LAB_PLAYING ? "En lecture" :
         ui.playback == LAB_PAUSED ? "En pause" : ui.playback == LAB_STOPPED ? "Arrêt" :
         "État non communiqué.", p->low);
    if (ui.connected && !(ui.phone_keys & 7))
        text(47, 314, BODY, "Commandes indisponibles.", p->low);
    text(536, 128, CAPTION, ui.save_error ? "NON ENREGISTRÉ" :
         ui.connected ? "AUDIO TÉLÉPHONE" : "VOLUME À LA REPRISE", ui.save_error ? p->caution : p->accent);
    char digits[12] = "";
    text(536, 211, DISPLAY, number(digits + 11, ui.volume), p->ink);
    for (int i = 0; i < 10; ++i)
        round_fill((LabRect){536 + 22 * i, 243, 20, 6}, 3, i < ui.volume ? p->accent : p->edge);
}

static void tile(int x, const char *title, const char *hint, const char *button)
{
    panel((LabRect){x, 94, 368, 220});
    round_fill((LabRect){x + 24, 114, 58, 58}, 16, p->tint);
    text(x + 23, 221, DISPLAY, title, p->ink);
    text(x + 25, 252, BODY, hint, p->low);
    if (button) {
        round_fill((LabRect){x + 20, 268, 328, 34}, 12, p->accent);
        text(x + 36, 291, BUTTON, button, p->on_accent);
        icon(RIGHT, x + 326, 285, p->on_accent);
    }
}

static void hexadecimal(char *dst, unsigned value, int width)
{
    while (width) {
        dst[--width] = "0123456789ABCDEF"[value & 15];
        value >>= 4;
    }
}

static void notification(void)
{
    panel((LabRect){24, 324, 752, 59});
    text(44, 347, CAPTION, "NOTIFICATION MICOM", p->accent);
    if (!ui.theme && ui.lights) {
        text(612, 347, CAPTION, "MODE AUTO", p->accent);
        text(612, 371, BUTTON, ui.lights == 2 ? "Thème nuit" : "Thème jour", p->ink);
    }
    if (!ui.seen) {
        text(44, 371, BODY, "Aucune notification reçue.", p->low);
        return;
    }
    char code[] = "0x8064  code 0x0000";
    char value[] = "valeur 0x00000000";
    int width = ui.code > 0xff ? 4 : 2;
    hexadecimal(code + 15, ui.code, width);
    code[15 + width] = 0;
    hexadecimal(value + 9, ui.value, 8);
    text(44, 371, BODY, code, p->ink);
    text(262, 371, BODY, value, p->low);
    if (!ui.has_temperature)
        return;
    text(428, 347, CAPTION, "TEMPÉRATURE", p->accent);
    /* The unit is the low byte, the signed temperature is above it. */
    int temperature = (int)ui.temperature >> 8;
    if (temperature == 0x1a2) {
        text(428, 371, BUTTON, "Indisponible", p->ink);
        return;
    }
    char digits_end[12] = "";
    const char *label = number(digits_end + 11, temperature);
    text(428, 371, BUTTON, label, p->ink);
    int x = 428 + text_width(BUTTON, label);
    disk(x + 8, 361, 3, p->ink); /* The font has no degree sign. */
    disk(x + 8, 361, 1, p->surface);
    text(x + 15, 371, BUTTON, (ui.temperature & 255) == 2 ? "F" : "C", p->ink);
}

static void home(void)
{
    /* Without a projection adapter there is no phone to report. */
    const struct PhoneStatus *phone = &phones[ui.phone ? ui.phone : LAB_PHONE_UNPLUGGED];
    tile(24, "Radio FM", "FM, AM, mémoires et sources.", "Voir la radio");
    icon(RECEIVER, 77, 143, p->accent);
    tile(408, "Android Auto", call_status() ? call_status() : phone->hint,
         phone->action ? phone->button : 0);
    round_fill((LabRect){450, 128, 18, 30}, 4, p->accent);
    round_fill((LabRect){452, 132, 14, 21}, 2, p->tint);
    Color color = ui.phone ? phone_color() : p->low;
    disk(507, 143, 4, color);
    text(520, 149, BUTTON, phone->status, color);
    notification();
}

static void call_draw(void)
{
    static const char *const titles[] = {"Appel terminé", "Appel entrant", "Appel sortant", "Appel en cours"};
    panel((LabRect){24, 94, 752, 274});
    text(46, 128, CAPTION, "TÉLÉPHONE BLUETOOTH", p->accent);
    centered((LabRect){24, 134, 752, 70}, DISPLAY, titles[ui.bluetooth.call], p->ink);
    if (ui.bluetooth.call == BLUE_TALKING)
        centered((LabRect){24, 200, 752, 30}, BODY, ui.bluetooth.car_audio < 0 ?
                 "Connexion audio…" : ui.bluetooth.car_audio == 0 ?
                 "Son sur le téléphone" : "Son sur la voiture", p->low);
}

static void draw_button(int index)
{
    const Button *b = buttons + index;
    LabRect r = b->control.bounds;
    int selected = b->control.selected == 1;
    if (index < TABS) {
        if (selected)
            round_fill(r, 12, p->tint);
        icon(nav_icons[index], r.x + 28, r.y + 27, selected ? p->accent : p->low);
        text(r.x + 52, r.y + 33, BUTTON, b->control.label, selected ? p->accent : p->ink);
    } else if (ui.page != HOME || r.y < 90) {
        Color ink = selected ? p->on_accent : b->action ? p->ink : p->low;
        round_fill(r, 13, selected ? p->accent : r.y < 150 || ui.page == PRESETS || ui.page == STATIONS || ui.page == SETTINGS || ui.page == APPEARANCE ? p->surface : p->raised);
        if (ui.page == PRESETS && r.y > 140) {
            char slot[12] = "";
            text(r.x + 11, r.y + 20, CAPTION, number(slot + 11, b->arg % RADIO_PRESETS + 1), ink);
            r.y += 14;
            r.height -= 14;
        }
        const char *label = b->control.label;
        enum Font size = (label[0] && !label[1]) || b->action == LAB_SOURCE ||
                         b->action == LAB_BLUE_COMMAND ? TITLE : BUTTON;
        centered(r, size, label, ink);
    }
}

void lab_draw(unsigned short *pixels)
{
    p = lab_night() ? &night : &day;
    raster_begin(pixels);
    fill((LabRect){0, 0, LAB_WIDTH, LAB_HEIGHT}, p->base);
    if (lab_standby()) {
        char time[9];
        clock_label(time);
        fill((LabRect){0, 0, LAB_WIDTH, LAB_HEIGHT}, night.base);
        centered((LabRect){24, 139, 752, 107}, DISPLAY, time, night.ink);
        centered((LabRect){24, 242, 752, 64}, BODY, ui.standby ? "Poste en veille" :
                 "Touchez l'écran pour revenir", night.low);
        return;
    }
    layout();
    header();
    switch (ui.page) {
    case HOME: home(); break;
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
