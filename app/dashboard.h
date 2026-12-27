/* SPDX-License-Identifier: MIT */
#ifndef DASHBOARD_H
#define DASHBOARD_H

#include "radio.h"

enum { LAB_WIDTH = 800, LAB_HEIGHT = 480 };
enum LabPlayer { LAB_SIMULATED, LAB_USB_READY, LAB_USB_MISSING, LAB_PLAYER_ERROR };
enum LabAction {
    LAB_NONE, LAB_QUIT, LAB_PLAY_AVI, LAB_PLAY_MKV, LAB_RELAUNCH_PHONE, LAB_RESUME_PHONE,
    LAB_PREVIOUS, LAB_PLAY_PAUSE, LAB_NEXT, LAB_NAVIGATION
};
enum LabPhone {
    LAB_NO_PHONE, /* Build without the projection adapter. */
    LAB_PHONE_READY, LAB_PHONE_WAITING, LAB_PHONE_RETRY,
    LAB_PHONE_UNPLUGGED, LAB_PHONE_DETECTING, LAB_PHONE_CONNECTING,
    LAB_PHONE_ENDED, LAB_PHONE_INTERRUPTED, LAB_PHONE_STORAGE, LAB_PHONE_ERROR
};
enum LabPlayback { LAB_UNREPORTED, LAB_STOPPED, LAB_PLAYING, LAB_PAUSED };
enum LabGps { LAB_GPS_OFF, LAB_GPS_WAITING, LAB_GPS_FIX, LAB_GPS_ERROR };

typedef struct {
    int latitude, longitude; /* Signed degrees times 10,000. */
    int satellites, altitude, utc; /* Metres and seconds since midnight UTC. */
} LabPosition;

typedef struct {
    int x, y, width, height;
} LabRect;

typedef struct {
    LabRect bounds;
    const char *label;
    int selected; /* -1 for a momentary button, 0 or 1 for a selectable button. */
} LabControl;

void lab_reset(void);
void lab_set_player(enum LabPlayer player);
/* Supplying a tuner snapshot replaces the selectable demo with a read-only source. */
void lab_set_radio(const RadioStation *station);
const RadioStation *lab_radio(void);
/* One bit per bound phone key, starting at LAB_PREVIOUS. */
void lab_set_phone(enum LabPhone phone, unsigned phone_keys, enum LabPlayback playback);
void lab_set_gps(enum LabGps status, const LabPosition *position);
int lab_showing_gps(void);
enum LabAction lab_tap(int x, int y);
void lab_draw(unsigned short *pixels);
int lab_volume(void);
int lab_night(void);
int lab_control(int index, LabControl *control);
/* Keeps the last MICOM message 0x8064 for the home screen. */
void lab_micom_event(unsigned code, unsigned value);
/* 0 is day, 1 is night, negative is ignored. Returns whether the known state changed. */
int lab_set_lights(int on);
void lab_show_radio(void);

#endif
