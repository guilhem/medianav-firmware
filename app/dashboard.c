/* SPDX-License-Identifier: MIT */
#include "dashboard.h"
#include "raster.h"

enum Page { HOME, RADIO, MEDIA, DISPLAY_SETTINGS, PAGE_COUNT, POSITION };
enum Action {
    GO_HOME, GO_RADIO, GO_MEDIA, GO_DISPLAY, SIDE_LEFT, SIDE_RIGHT, QUIT, PHONE
};
enum Icon { HOUSE, RECEIVER, PLAYER, SUN, SPEAKER, PAUSE, RIGHT, MARK };
enum { MEDIA_KEYS = 7, NAVIGATION_KEY = 8 };
/* Radio page controls: three sources, two frequency steps, two volume steps. */
enum { SOURCES = 3, STEP_DOWN = SOURCES, STEP_UP, QUIETER, LOUDER, RADIO_CONTROLS, VOLUME_MAX = 31 };

typedef struct {
    Color base, surface, raised, edge, ink, low, accent, tint, on_accent, caution;
} Palette;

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

static const char *const pages[] = {"Accueil", "Radio", "Médias", "Affichage"};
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

static struct {
    enum Page page;
    enum LabPlayer player;
    enum LabPhone phone;
    int connected;
    unsigned phone_keys;
    enum LabPlayback playback;
    enum LabGps gps;
    LabPosition position;
    Radio radio;
    int volume, unmuted, playing, daylight, mkv;
    int lights; /* 0 while unknown, then 1 + on. */
    int source, level, pending; /* Manager audio, as last confirmed. */
    struct {
        int seen;
        unsigned code, value, temperature;
        int has_temperature;
    } micom;
} state;
static const Palette *p;

void lab_reset(void)
{
    state.page = HOME;
    state.volume = state.unmuted = 6;
    radio_reset(&state.radio);
    state.playing = 0;
    state.daylight = 0;
    state.player = LAB_SIMULATED;
    lab_set_phone(LAB_NO_PHONE, 0, LAB_UNREPORTED);
    state.gps = LAB_GPS_OFF;
    state.mkv = 0;
    state.source = state.level = -1;
    state.pending = 0;
    state.lights = state.micom.seen = state.micom.has_temperature = 0;
}

void lab_micom_event(unsigned code, unsigned value)
{
    state.micom.seen = 1;
    state.micom.code = code;
    state.micom.value = value;
    if (code == 0xc9) {
        state.micom.has_temperature = 1;
        state.micom.temperature = value;
    }
}

int lab_set_lights(int on)
{
    if (on < 0 || state.lights == 1 + !!on)
        return 0;
    state.lights = 1 + !!on;
    state.daylight = !on;
    return 1;
}

void lab_show_radio(void)
{
    state.page = RADIO;
}

int lab_set_audio(int source, int volume, int pending)
{
    if (source < -1 || source > 9)
        source = -1;
    if (volume < 0 || volume > VOLUME_MAX)
        volume = -1;
    if (pending != 0 && pending != 1)
        pending = -1;
    if (state.source == source && state.level == volume && state.pending == pending)
        return 0;
    state.source = source;
    state.level = volume;
    state.pending = pending;
    return 1;
}

void lab_set_player(enum LabPlayer player)
{
    state.player = player;
}

void lab_set_radio(const RadioStation *station)
{
    radio_observe(&state.radio, station);
}

const RadioStation *lab_radio(void)
{
    if (state.page != RADIO)
        return 0;
    return radio_current(&state.radio);
}

void lab_set_phone(enum LabPhone phone, unsigned phone_keys, enum LabPlayback playback)
{
    state.phone = (unsigned)phone < sizeof phones / sizeof *phones ? phone : LAB_PHONE_ERROR;
    state.connected = phone == LAB_PHONE_READY || phone == LAB_PHONE_WAITING || phone == LAB_PHONE_RETRY;
    state.phone_keys = phone == LAB_PHONE_READY || phone == LAB_PHONE_RETRY ? phone_keys : 0;
    state.playback = state.connected && (unsigned)playback <= LAB_PAUSED ? playback : LAB_UNREPORTED;
}

void lab_set_gps(enum LabGps status, const LabPosition *position)
{
    state.gps = status;
    if (status == LAB_GPS_FIX) {
        if (position)
            state.position = *position;
        else
            state.gps = LAB_GPS_WAITING;
    }
    if (status == LAB_GPS_OFF && state.page == POSITION)
        state.page = HOME;
}

int lab_showing_gps(void)
{
    return state.page == POSITION;
}

static int usb_page(void)
{
    return state.page == MEDIA && !state.connected && state.player != LAB_SIMULATED;
}

static int mute_index(void)
{
    return PHONE + (phones[state.phone].action != LAB_NONE);
}

static int first_page_action(void)
{
    return mute_index() + state.connected;
}

static int media_slot(int index)
{
    /* Unbound keys leave a gap on screen, but the control list must be contiguous. */
    for (int slot = 0; slot < 3; ++slot)
        if ((state.phone_keys & (1u << slot)) && index-- == 0)
            return slot;
    return -1;
}

/* The command a radio control would send now, LAB_NONE if redundant or impossible. */
static enum LabAction radio_command(int control)
{
    int tuned = radio_current(&state.radio)->khz != 0;
    if (state.source < 0 || state.pending == 1)
        return LAB_NONE;
    if (control < SOURCES) {
        /* FM without a frequency may be on another band: asking for FM again is useful. */
        if (state.source == control && (control || tuned))
            return LAB_NONE;
        return (enum LabAction)(LAB_SOURCE_FM + control);
    }
    if (control <= STEP_UP && (state.source || !tuned))
        return LAB_NONE;
    if ((control == QUIETER && state.level <= 0) ||
        (control == LOUDER && (state.level < 0 || state.level >= VOLUME_MAX)))
        return LAB_NONE;
    return (enum LabAction)(LAB_SOURCE_FM + control);
}

/* Opening the radio page also asks for FM, unless it is already the source. */
static enum LabAction open_radio(void)
{
    state.page = RADIO;
    return radio_command(0);
}

int lab_volume(void)
{
    return state.volume;
}

int lab_night(void)
{
    return !state.daylight;
}

/* Takes an action number; lab_control() takes a position in the list on screen. */
static int find_control(int index, LabControl *control)
{
    if (index >= GO_HOME && index <= GO_DISPLAY) {
        *control = (LabControl){{30 + 188 * index, 397, 176, 54}, pages[index],
                                (int)state.page == index || (index == GO_HOME && lab_showing_gps())};
    } else if (index == SIDE_LEFT || index == SIDE_RIGHT) {
        int right = index == SIDE_RIGHT;
        LabRect bounds = {right ? 650 : 536, 276, 104, 63};
        if (usb_page())
            *control = (LabControl){bounds, right ? "MKV" : "AVI", state.mkv == right};
        else if (state.phone)
            *control = (LabControl){bounds, right ? "Augmenter le volume du téléphone" : "Baisser le volume du téléphone", -1};
        else
            *control = (LabControl){bounds, right ? "Augmenter le volume de démo" : "Baisser le volume de démo", -1};
    } else if (index == QUIT) {
        *control = (LabControl){{652, 19, 124, 54}, "Quitter", -1};
    } else if (index == PHONE && phones[state.phone].action) {
        *control = (LabControl){{435, 19, 198, 54}, phones[state.phone].button, -1};
    } else if (index == mute_index() && state.connected) {
        *control = (LabControl){{650, 168, 104, 54}, state.volume ? "Couper" : "Rétablir", -1};
    } else {
        int action;
        if (index < first_page_action())
            return 0;
        action = index - first_page_action();
        switch (state.page) {
        case HOME:
            if (action == 0)
                *control = (LabControl){{24, 94, 368, 220}, "Radio FM", -1};
            else if (action == 1 && phones[state.phone].action)
                *control = (LabControl){{408, 94, 368, 220}, "Android Auto", -1};
            else
                return 0;
            break;
        case POSITION:
            if (action != 0)
                return 0;
            *control = (LabControl){{46, 276, 175, 63}, "Retour", -1};
            break;
        case RADIO: {
            static const LabControl radio[RADIO_CONTROLS] = {
                {{24, 94, 242, 60}, "FM", 0},
                {{279, 94, 242, 60}, "AUX", 0},
                {{534, 94, 242, 60}, "USB", 0},
                {{46, 302, 201, 70}, "Fréquence -", -1},
                {{275, 302, 201, 70}, "Fréquence +", -1},
                {{536, 302, 99, 70}, "Baisser le volume du poste", -1},
                {{655, 302, 99, 70}, "Augmenter le volume du poste", -1},
            };
            if (action >= RADIO_CONTROLS)
                return 0;
            *control = radio[action];
            if (action < SOURCES)
                control->selected = state.source == action && (action || radio_current(&state.radio)->khz);
            break;
        }
        case MEDIA:
            if (state.connected) {
                static const LabControl commands[] = {
                    {{46, 276, 124, 63}, "Précédent", -1},
                    {{178, 276, 167, 63}, "Lecture / pause", -1},
                    {{353, 276, 123, 63}, "Suivant", -1},
                };
                int slot = media_slot(action);
                if (slot < 0)
                    return 0;
                *control = commands[slot];
                break;
            }
            if (action != 0)
                return 0;
            *control = (LabControl){{46, 276, 175, 63}, usb_page() ? "Lire la vidéo" :
                                    state.playing ? "Pause démo" : "Lire la démo", -1};
            break;
        case DISPLAY_SETTINGS:
            if (state.lights)
                return 0;
            if (action >= 2)
                return 0;
            *control = (LabControl){{46 + action * 139, 276, 129, 63}, action ? "Jour" : "Nuit",
                                    action == state.daylight};
            break;
        default:
            return 0;
        }
    }
    return 1;
}

static int action_at(int index)
{
    /* Home and Radio have no phone volume panel, so the side and mute actions leave the list. */
    if ((state.page == HOME || state.page == RADIO) && index >= SIDE_LEFT) {
        if (index > PHONE + RADIO_CONTROLS) /* Longest list; also keeps the sum from overflowing. */
            return -1;
        index += 2;
        if (state.connected && index >= mute_index())
            ++index;
    }
    return index;
}

int lab_control(int index, LabControl *control)
{
    return find_control(action_at(index), control);
}

enum LabAction lab_tap(int x, int y)
{
    LabControl control;
    for (int index = 0; lab_control(index, &control); index++) {
        const int action = action_at(index);
        const LabRect r = control.bounds;
        if (x < r.x || x >= r.x + r.width || y < r.y || y >= r.y + r.height)
            continue;
        if (action == QUIT)
            return LAB_QUIT;
        if (action == PHONE && phones[state.phone].action)
            return phones[state.phone].action;
        if (action == GO_RADIO)
            return open_radio();
        if (action <= GO_DISPLAY)
            state.page = (enum Page)action;
        else if (usb_page()) {
            if (action == first_page_action())
                return state.mkv ? LAB_PLAY_MKV : LAB_PLAY_AVI;
            state.mkv = action == SIDE_RIGHT;
            state.player = LAB_USB_READY;
        } else if (action == SIDE_LEFT)
            state.volume -= state.volume > 0;
        else if (action == SIDE_RIGHT)
            state.volume += state.volume < 10;
        else if (action == mute_index() && state.connected)
            state.volume = state.volume ? 0 : state.unmuted;
        else if (state.page == HOME && action != first_page_action())
            return phones[state.phone].action;
        else if (state.page == HOME) {
            if (action == first_page_action())
                return open_radio();
            else if (state.phone_keys & NAVIGATION_KEY)
                return LAB_NAVIGATION;
            else
                state.page = POSITION;
        } else if (state.page == POSITION)
            state.page = HOME;
        else if (state.page == RADIO)
            return radio_command(action - first_page_action());
        else if (state.page == MEDIA && state.connected)
            return LAB_PREVIOUS + media_slot(action - first_page_action());
        else if (state.page == MEDIA)
            state.playing = !state.playing;
        else if (state.page == DISPLAY_SETTINGS)
            state.daylight = action - first_page_action();
        if (state.volume)
            state.unmuted = state.volume;
        return LAB_NONE;
    }
    return LAB_NONE;
}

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

static void panel(LabRect r)
{
    round_fill(r, 18, p->edge);
    round_fill((LabRect){r.x + 1, r.y + 1, r.width - 2, r.height - 2}, 17, p->surface);
}

static Color phone_color(void)
{
    switch (phones[state.phone].indicator) {
    case WARNING:
        return p->caution;
    case IDLE:
        return p->low;
    default:
        return p->accent;
    }
}

static void header(void)
{
    round_fill((LabRect){24, 21, 49, 49}, 13, p->tint);
    icon(MARK, 48, 45, p->accent);
    text(89, state.phone ? 44 : 46, TITLE, "Media Nav Lab", p->ink);
    if (state.phone) {
        const struct PhoneStatus *status = &phones[state.phone];
        text(90, 68, BODY, "Android Auto", p->low);
        disk(211, 62, 4, phone_color());
        text(225, 68, BUTTON, status->status, phone_color());
        if (status->action) {
            LabControl phone;
            find_control(PHONE, &phone);
            round_fill(phone.bounds, 12, p->accent);
            text(456, 52, BUTTON, phone.label, p->on_accent);
            icon(RIGHT, 606, 46, p->on_accent);
        }
    } else {
        text(90, 67, CAPTION, "PROTOTYPE TACTILE", p->low);
        round_fill((LabRect){464, 26, 169, 40}, 20, p->tint);
        disk(484, 45, 4, p->accent);
        text(499, 51, CAPTION, state.player ? "DÉMO AVEC USB" : "DÉMO SANS SON", p->accent);
    }
    LabControl quit;
    find_control(QUIT, &quit);
    round_fill(quit.bounds, 11, p->raised);
    line(673, 40, 685, 52, 2, p->ink);
    line(673, 52, 685, 40, 2, p->ink);
    text(696, 52, BUTTON, quit.label, p->ink);
}

static void phone_panel(void)
{
    const struct PhoneStatus *status = &phones[state.phone];
    Color color = phone_color();
    text(46, 128, CAPTION, "PROJECTION USB", p->accent);
    text(45, 191, DISPLAY, status->status, p->ink);
    text(47, 229, BODY, status->hint, p->low);

    ring(416, 184, 60, 1, p->edge);
    disk(416, 184, 48, status->indicator == ONLINE ? p->tint : p->raised);
    round_fill((LabRect){394, 149, 44, 71}, 9, color);
    round_fill((LabRect){397, 152, 38, 65}, 6, p->surface);
    round_fill((LabRect){408, 152, 16, 3}, 1, color);
    round_fill((LabRect){409, 211, 14, 2}, 1, color);
    if (status->indicator == ONLINE) {
        line(406, 184, 413, 191, 3, color);
        line(413, 191, 427, 176, 3, color);
    } else if (status->indicator == WARNING) {
        line(416, 173, 416, 185, 3, color);
        disk(416, 192, 2, color);
    } else if (status->indicator == BUSY) {
        for (int i = -1; i <= 1; ++i)
            disk(416 + i * 10, 184, 2, color);
    } else {
        line(406, 184, 426, 184, 3, color);
    }
}

static void decorative_signal(void)
{
    static const unsigned char amplitude[] = {10, 19, 34, 52, 81, 46, 64, 34, 15, 8};
    for (int radius = 30; radius <= 84; radius += 18)
        ring(404, 231, radius, 1, p->edge);
    for (int i = 0; i < 10; i++) {
        int height = amplitude[i];
        if (state.page == MEDIA && !state.playing)
            height = 8;
        round_fill((LabRect){346 + 12 * i, 231 - height / 2, 5, height}, 2,
                   i >= 2 && i <= 7 ? p->accent : p->low);
    }
    disk(441, 155, 4, p->accent);
    disk(322, 252, 3, p->low);
}

static void action_button(int index, LabControl control)
{
    LabRect r = control.bounds;
    if (state.page == MEDIA && state.connected) {
        int slot = media_slot(index - first_page_action());
        round_fill(r, 11, slot == 1 ? p->accent : p->raised);
        text(r.x + (slot == 2 ? 28 : 16), r.y + 38, BUTTON, control.label, slot == 1 ? p->on_accent : p->ink);
        return;
    }
    int highlighted = control.selected == 1 || (state.page == HOME && index == first_page_action() && !phones[state.phone].action) ||
                      state.page == POSITION || state.page == MEDIA;
    Color ink = highlighted ? p->on_accent : p->ink;

    round_fill(r, 11, highlighted ? p->accent : p->raised);
    text(r.x + 16, r.y + 38, BUTTON, control.label, ink);
    if (state.page == HOME || state.page == MEDIA)
        icon(state.page == HOME ? RIGHT : state.playing ? PAUSE : PLAYER,
             r.x + r.width - 25, r.y + 31, ink);
}

static void digits(char *dst, unsigned value, int width)
{
    while (width) {
        dst[--width] = '0' + value % 10;
        value /= 10;
    }
}

static void coordinate(int x, int value, const char *directions)
{
    unsigned magnitude = value < 0 ? 0u - (unsigned)value : (unsigned)value;
    char label[] = "000,0000 N";
    digits(label, magnitude / 10000, 3);
    digits(label + 4, magnitude % 10000, 4);
    label[9] = directions[value < 0];
    int skip = (magnitude < 1000000) + (magnitude < 100000);
    text(x, 179, TITLE, label + skip, p->ink);
}

static const char *number(char *end, int value)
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

static void position_panel(void)
{
    text(46, 128, CAPTION, "GPS SIMULÉ", p->accent);
    if (state.gps != LAB_GPS_FIX) {
        int error = state.gps == LAB_GPS_ERROR;
        text(46, 192, TITLE, error ? "GPS indisponible" : "Recherche du signal", p->ink);
        text(46, 229, BODY, error ? "Revenez à l'accueil et réessayez." :
                                  "En attente d'une position simulée.", p->low);
        return;
    }
    LabPosition fix = state.position;
    char time[] = "00:00:00 UTC", satellites[] = "            satellites", altitude[] = "            m";
    digits(time, fix.utc / 3600, 2);
    digits(time + 3, fix.utc / 60 % 60, 2);
    digits(time + 6, fix.utc % 60, 2);
    text(365, 128, CAPTION, time, p->low);
    coordinate(46, fix.latitude, "NS");
    coordinate(267, fix.longitude, "EO");
    text(46, 205, CAPTION, "LATITUDE", p->low);
    text(267, 205, CAPTION, "LONGITUDE", p->low);
    text(46, 249, BODY, number(satellites + 11, fix.satellites), p->ink);
    text(267, 249, BODY, "Altitude", p->low);
    text(351, 249, BODY, number(altitude + 11, fix.altitude), p->ink);
}

static void station_panel(void)
{
    const RadioStation *station = lab_radio();
    int named = station->ps[0] != 0;
    char frequency[RADIO_LABEL];
    panel((LabRect){24, 164, 474, 220});
    if (state.source > 0) {
        text(46, 190, CAPTION, "SOURCE AUDIO", p->accent);
        text(45, 238, DISPLAY, state.source == 1 ? "Entrée AUX" :
                               state.source == 2 ? "Audio USB" :
                               state.source == 9 ? "Aucune source" : "Autre source", p->ink);
        text(47, 266, BODY, "Sélectionnez FM pour régler la fréquence.", p->low);
        return;
    }
    text(46, 190, CAPTION, state.source < 0 ? "TUNER EN LECTURE SEULE" : "TUNER FM", p->accent);
    if (!station->khz) {
        text(46, 236, TITLE, "FM indisponible", p->ink);
        text(46, 270, BODY, "En attente des données du poste.", p->low);
        return;
    }
    radio_frequency(frequency, station->khz);
    if (named || station->text[0]) {
        round_fill((LabRect){405, 171, 70, 28}, 12, p->tint);
        text(426, 190, CAPTION, "RDS", p->accent);
    }
    if (named) {
        text(45, 238, text_width(DISPLAY, station->ps) > 280 ? TITLE : DISPLAY, station->ps, p->ink);
        text(475 - text_width(TITLE, frequency), 237, TITLE, frequency, p->low);
    } else {
        text(45, 238, DISPLAY, frequency, p->ink);
    }
    if (station->text[0]) {
        const char *line = station->text;
        for (int y = 266; *line && y < 300; y += 22)
            line = text_line(47, y, 427, BODY, line, p->low);
    } else {
        text(47, 266, BODY, named ? "Aucun texte diffusé." : "Nom de station indisponible.", p->low);
    }
}

static void radio_page(void)
{
    LabControl control;
    char level[12] = "";
    station_panel();
    panel((LabRect){514, 164, 262, 220});
    text(536, 190, CAPTION, "VOLUME DU POSTE", p->accent);
    text(536, 242, DISPLAY, state.level < 0 ? "--" : number(level + 11, state.level), p->ink);
    text(622, 242, BODY, "/ 31", p->low);
    round_fill((LabRect){536, 254, 218, 6}, 3, p->edge);
    if (state.level > 0)
        round_fill((LabRect){536, 254, 7 * state.level + 1, 6}, 3, p->accent);
    if (state.pending)
        text(536, 288, BUTTON, state.pending > 0 ? "En cours..." : "Non confirmé", state.pending > 0 ? p->accent : p->caution);
    else if (state.source < 0)
        text(536, 288, BODY, "Indisponible", p->low);

    for (int i = 0; i < RADIO_CONTROLS; i++) {
        find_control(first_page_action() + i, &control);
        LabRect r = control.bounds;
        int selected = control.selected == 1;
        Color ink = selected ? p->on_accent : radio_command(i) ? p->ink : p->low;
        if (i < SOURCES)
            panel(r);
        if (i >= SOURCES || selected)
            round_fill(r, i < SOURCES ? 18 : 11, selected ? p->accent : p->raised);
        if (i >= QUIETER) {
            int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
            line(cx - 12, cy, cx + 12, cy, 4, ink);
            if (i == LOUDER)
                line(cx, cy - 12, cx, cy + 12, 4, ink);
        } else {
            text(r.x + (r.width - text_width(TITLE, control.label)) / 2, r.y + r.height / 2 + 10,
                 TITLE, control.label, ink);
        }
    }
}

static void primary(void)
{
    LabControl control;
    panel((LabRect){24, 94, 474, 274});
    switch (state.page) {
    case HOME:
        if (state.phone) {
            phone_panel();
            break;
        }
        decorative_signal();
        text(46, 128, CAPTION, "ACCUEIL", p->accent);
        text(46, 192, DISPLAY, "Bienvenue", p->ink);
        text(47, 229, BODY, "Essayez la radio et les médias.", p->low);
        break;
    case POSITION:
        position_panel();
        break;
    case MEDIA:
        if (state.connected) {
            text(46, 128, CAPTION, "MÉDIAS DU TÉLÉPHONE", p->accent);
            text(46, 192, DISPLAY, "Android Auto", p->ink);
            if (state.phone == LAB_PHONE_WAITING) {
                text(47, 229, BODY, "Reprise en cours...", p->low);
            } else {
                if (state.playback) {
                    text(47, 229, BODY, "Dernier état reçu", p->low);
                    text(212, 229, BUTTON, state.playback == LAB_PLAYING ? "En lecture" :
                                          state.playback == LAB_PAUSED ? "En pause" : "Arrêt", p->accent);
                } else {
                    text(47, 229, BODY, "État non communiqué.", p->low);
                }
                if (!(state.phone_keys & MEDIA_KEYS))
                    text(47, 314, BODY, "Commandes indisponibles.", p->low);
            }
            round_fill((LabRect){408, 155, 62, 62}, 16, p->tint);
            icon(PLAYER, 439, 186, p->accent);
            break;
        }
        decorative_signal();
        text(46, 128, CAPTION, "MÉDIAS", p->accent);
        text(46, 192, DISPLAY, usb_page() ? "Vidéo USB" : "Lecteur", p->ink);
        text(47, 229, BODY, state.player == LAB_USB_MISSING ? "Vidéo USB introuvable." :
                            state.player == LAB_PLAYER_ERROR ? "Échec de la lecture." :
                            usb_page() ? "Volume à régler sur le PC." :
                            state.playing ? "Lecture simulée, sans le son." :
                                            "Aucun son en mode démo.", p->low);
        break;
    case DISPLAY_SETTINGS:
        text(46, 128, CAPTION, "AFFICHAGE", p->accent);
        text(46, 192, DISPLAY, "Apparence", p->ink);
        if (state.lights) {
            text(47, 229, BODY, "Automatique, selon les feux.", p->low);
            text(47, 314, BUTTON, state.lights == 2 ? "Feux allumés, thème nuit" :
                                                      "Feux éteints, thème jour", p->ink);
        } else
        text(47, 229, BODY, "Choisissez le thème de la démo.", p->low);
        round_fill((LabRect){408, 155, 62, 62}, 16, p->tint);
        icon(SUN, 439, 186, p->accent);
        break;
    default:
        break;
    }
    for (int i = first_page_action(); find_control(i, &control); i++)
        action_button(i, control);
}

static void side_panel(void)
{
    LabControl control;
    char number[] = {'0' + state.volume / 10, '0' + state.volume % 10, '\0'};
    panel((LabRect){514, 94, 262, 274});
    if (usb_page()) {
        text(536, 128, CAPTION, "FICHIER SUR LA CLÉ", p->accent);
        text(536, 172, TITLE, state.mkv ? "video.mkv" : "video.avi", p->ink);
        text(536, 246, BODY, "Choisissez le format", p->low);
        for (int i = SIDE_LEFT; i <= SIDE_RIGHT; i++) {
            find_control(i, &control);
            LabRect r = control.bounds;
            round_fill(r, 11, control.selected ? p->accent : p->raised);
            text(r.x + 36, r.y + 38, BUTTON, control.label, control.selected ? p->on_accent : p->ink);
        }
        return;
    }
    text(536, 128, CAPTION, state.connected ? "AUDIO TÉLÉPHONE" :
                            state.phone ? "AUDIO À LA REPRISE" : "AUDIO SIMULÉ", p->accent);
    text(536, 162, TITLE, state.connected && !state.volume ? "Son coupé" : "Volume", p->ink);
    text(536, 215, DISPLAY, number, p->ink);
    text(597, 215, BODY, "/ 10", p->low);
    if (state.connected) {
        find_control(mute_index(), &control);
        round_fill(control.bounds, 11, state.volume ? p->raised : p->accent);
        text(668, 201, BUTTON, control.label, state.volume ? p->ink : p->on_accent);
    } else {
        round_fill((LabRect){706, 171, 48, 48}, 13, p->tint);
        icon(SPEAKER, 730, 195, p->accent);
    }
    for (int i = 0; i < 10; i++) {
        round_fill((LabRect){536 + 22 * i, 243, 20, 6}, 3,
                   i < state.volume ? p->accent : p->edge);
    }
    for (int i = SIDE_LEFT; i <= SIDE_RIGHT; i++) {
        find_control(i, &control);
        LabRect r = control.bounds;
        int cx = r.x + r.width / 2, cy = r.y + r.height / 2;
        Color ink = i == SIDE_LEFT ? (state.volume ? p->ink : p->low)
                                    : (state.volume < 10 ? p->ink : p->low);
        round_fill(r, 11, p->raised);
        line(cx - 8, cy, cx + 8, cy, 3, ink);
        if (i == SIDE_RIGHT)
            line(cx, cy - 8, cx, cy + 8, 3, ink);
    }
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
    if (state.lights) {
        text(612, 347, CAPTION, "MODE AUTO", p->accent);
        text(612, 371, BUTTON, state.lights == 2 ? "Thème nuit" : "Thème jour", p->ink);
    }
    if (!state.micom.seen) {
        text(44, 371, BODY, "Aucune notification reçue.", p->low);
        return;
    }
    char code[] = "0x8064  code 0x0000";
    char value[] = "valeur 0x00000000";
    int width = state.micom.code > 0xff ? 4 : 2;
    hexadecimal(code + 15, state.micom.code, width);
    code[15 + width] = 0;
    hexadecimal(value + 9, state.micom.value, 8);
    text(44, 371, BODY, code, p->ink);
    text(262, 371, BODY, value, p->low);
    if (!state.micom.has_temperature)
        return;
    text(428, 347, CAPTION, "TEMPÉRATURE", p->accent);
    /* The unit is the low byte, the signed temperature is above it. */
    int temperature = (int)state.micom.temperature >> 8;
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
    text(x + 15, 371, BUTTON, (state.micom.temperature & 255) == 2 ? "F" : "C", p->ink);
}

static void home(void)
{
    /* Without a projection adapter there is no phone to report. */
    const struct PhoneStatus *phone = &phones[state.phone ? state.phone : LAB_PHONE_UNPLUGGED];
    tile(24, "Radio FM", state.radio.preset < 0 ? "Sources, fréquence et volume." :
                                                   "Démo de la radio, sans le son.", "Voir la radio");
    icon(RECEIVER, 77, 143, p->accent);
    tile(408, "Android Auto", phone->hint, phone->action ? phone->button : 0);
    round_fill((LabRect){450, 128, 18, 30}, 4, p->accent);
    round_fill((LabRect){452, 132, 14, 21}, 2, p->tint);
    Color color = state.phone ? phone_color() : p->low;
    disk(507, 143, 4, color);
    text(520, 149, BUTTON, phone->status, color);
    notification();
}

static void navigation(void)
{
    LabControl control;
    panel((LabRect){24, 391, 752, 67});
    for (int i = 0; i < PAGE_COUNT; i++) {
        lab_control(i, &control);
        LabRect r = control.bounds;
        if (control.selected)
            round_fill(r, 12, p->tint);
        icon(nav_icons[i], r.x + 28, r.y + 27, control.selected ? p->accent : p->low);
        text(r.x + 52, r.y + 33, BUTTON, control.label, control.selected ? p->accent : p->ink);
    }
}

void lab_draw(unsigned short *pixels)
{
    p = state.daylight ? &day : &night;
    raster_begin(pixels);
    fill((LabRect){0, 0, LAB_WIDTH, LAB_HEIGHT}, p->base);
    header();
    if (state.page == HOME) {
        home();
        navigation();
        return;
    }
    if (state.page == RADIO) {
        radio_page();
    } else {
        primary();
        side_panel();
    }
    navigation();
}
