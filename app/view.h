/* SPDX-License-Identifier: MIT */
#pragma once
#include "raster.h"

enum Page {
    HOME, RADIO, MEDIA, SETTINGS, TABS,
    PRESETS = TABS, STATIONS, SOUND, TONE, OPTIONS, APPEARANCE, CLOCK, TRIP, ECO, SYSTEM,
    TRACKS, VIDEO, BLUETOOTH, CALL
};
enum UiAction {
    GO = 100, OPEN_RADIO, DARK, THEME, CLOCK_FORMAT, CLOCK_ADJUST,
    SAVE_MODE, SCROLL, GAIN, PHONE_MUTE, VIDEO_FORMAT
};

typedef struct {
    Color base, surface, raised, edge, ink, low, accent, tint, on_accent, caution;
} Palette;

typedef struct {
    enum Page page, before_call;
    enum LabPhone phone;
    unsigned phone_keys;
    enum LabPlayback playback;
    LabPhoneInfo info;
    enum LabPlayer player;
    int connected, volume, unmuted, mkv;
    Bluetooth bluetooth;
    int lights, theme, dark, standby, minutes, twelve, clock_offset, save_error;
    int seen, has_temperature;
    unsigned code, value, temperature;
    MicomAudio audio;
    int enabled, status, muted, restore, saving, scroll;
    Trip trip;
    LocalAudioStatus usb;
    const char *(*track_title)(int);
} Dashboard;

extern Dashboard ui;
extern const Palette *p;

/* One layout pass defines both touch regions and drawing order. */
void button(LabRect r, const char *label, int action, int arg, int selected);
void panel(LabRect r);
const char *number(char *end, int value);
void centered(LabRect r, enum Font face, const char *label, Color ink);
void clock_label(char label[9]);
void notice(void);
void radio_layout(void);
void radio_draw(void);
void settings_layout(void);
void settings_draw(void);
void usb_layout(void);
void usb_draw(void);
