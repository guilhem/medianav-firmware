/* SPDX-License-Identifier: MIT */
#pragma once
#include "raster.h"

/* Stored in preferences. Keep these values stable. */
enum Language { LANG_FR = 0, LANG_EN = 1, LANG_ES = 2, LANG_IT = 3, LANG_DE = 4, LANG_COUNT };
enum TextId {
    T_NONE,
#define MESSAGE(id, fr, en, es, it, de) T_##id,
#include "messages.def"
#undef MESSAGE
    T_COUNT
};
const char *tr(enum TextId id);
char decimal_separator(void);

enum Page {
    HOME, RADIO, MEDIA, SETTINGS, TABS,
    PRESETS = TABS, STATIONS, SOUND, TONE, OPTIONS, APPEARANCE, CLOCK, TRIP, ECO, SYSTEM,
    TRACKS, VIDEO, BLUETOOTH, CALL, VEHICLE, SENSORS
};
enum UiAction {
    GO = 100, OPEN_RADIO, DARK, THEME, LANGUAGE, CLOCK_FORMAT, CLOCK_ADJUST,
    SAVE_MODE, SCROLL, GAIN, PHONE_MUTE, VIDEO_FORMAT
};

typedef struct {
    Color base, surface, raised, edge, ink, low, accent, tint, on_accent, caution;
    Color disabled, good, danger, bar;
} Palette;

typedef struct {
    enum Page page, origin, before_call, before_origin;
    struct {
        LabRect bounds;
        int action, arg;
    } press;
    enum LabPhone phone;
    unsigned phone_keys;
    enum LabPlayback playback;
    LabPhoneInfo info;
    enum LabPlayer player;
    int connected, volume, unmuted, mkv;
    Bluetooth bluetooth;
    enum Language language;
    int banner, theme, dark, standby, minutes, twelve, clock_offset, save_error;
    int seen;
    unsigned code, value, temperature;
    MicomAudio audio;
    int enabled, status, muted, restore, saving, scroll;
    Vehicle vehicle;
    LocalAudioStatus usb;
    const char *(*track_title)(int);
} Dashboard;

extern Dashboard ui;
extern const Palette *p;

enum Icon {
    NONE, HOUSE, RECEIVER, PLAYER, SLIDERS, SPEAKER, PAUSE, RIGHT, MARK,
    BACK, POWER, PHONE, HANDSET, HANGUP, NEXT, PREV, SEEK_UP, SEEK_DOWN, PLUS, MINUS,
    CHECK, FORWARD, MUSIC, BT, SUN, MOON, CLOCK_FACE, CAR, ROUTE, SYSTEM_INFO, TONE_BARS,
    AUTO_THEME, RELOAD, LIST, SAVE, SHUFFLE, REPEAT, STOP, MUTE, USB, SCREEN, GLOBE,
};
enum ButtonStyle { NORMAL, TAB, AREA, MENU, TRACK, SLOT, STATION, SYMBOL };
void icon(enum Icon symbol, int x, int y, Color color);
void captioned(LabRect r, enum Icon symbol, enum Font face, const char *label, Color ink);
void meter(LabRect r, int value, int maximum, Color ink);
void volume_draw(int phone);
void volume_layout(int phone);
int bluetooth_music(void);
void transport(int live);
void media_layout(void);
void media_draw(void);
const char *phone_hint(void);
const char *phone_status(void);
void back_button(void);

/* One layout pass defines both touch regions and drawing order. */
void control(LabRect r, const char *label, int action, int arg, int selected, enum Icon symbol, enum ButtonStyle style);
void button(LabRect r, const char *label, int action, int arg, int selected);
void icon_button(LabRect r, const char *label, int action, int arg, int selected, enum Icon symbol);
void panel(LabRect r);
const char *number(char *end, int value);
void centered(LabRect r, enum Font face, const char *label, Color ink);
void clock_label(char label[9]);
void radio_layout(void);
void radio_draw(void);
void settings_layout(void);
void settings_draw(void);
void usb_layout(void);
void usb_draw(void);
void vehicle_layout(void);
void vehicle_draw(void);
void vehicle_strip(void);
void vehicle_banner(void);
char *append(char *out, const char *part);
char *append_number(char *out, int value);
char *append_two(char *out, int value);
