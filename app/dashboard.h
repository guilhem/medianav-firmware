/* SPDX-License-Identifier: MIT */
#pragma once

#include "micom.h"
#include "vehicle.h"
#include "bluetooth.h"
#include "local_types.h"

enum { LAB_WIDTH = 800, LAB_HEIGHT = 480 };
enum LabAction {
    LAB_NONE, LAB_QUIT, LAB_PLAY_AVI, LAB_PLAY_MKV,
    LAB_RELAUNCH_PHONE, LAB_RESUME_PHONE, LAB_PREVIOUS, LAB_PLAY_PAUSE, LAB_NEXT, LAB_NAVIGATION,
    LAB_VOICE, /* value is 1 for a long press, already classified by the manager. */
    LAB_SOURCE, LAB_VOLUME, LAB_SILENCE, LAB_RESTORE, LAB_STEP, LAB_SEEK,
    LAB_SCAN, LAB_STOP_SCAN, LAB_RECALL, LAB_STORE, LAB_LESS, LAB_MORE,
    LAB_USB_TOGGLE, LAB_USB_SKIP, LAB_USB_TRACK, LAB_USB_STOP,
    LAB_USB_SCAN, LAB_USB_REPEAT, LAB_USB_SHUFFLE, LAB_BLUE_REFRESH, LAB_BLUE_PAIR,
    LAB_BLUE_COMMAND /* value is an enum BlueCommand. */
};
enum Source { SRC_FM, SRC_AM, SRC_AUX, SRC_USB, SRC_BLUETOOTH };
typedef struct {
    enum LabAction kind;
    int value;
} LabRequest;

enum LabPhone {
    LAB_NO_PHONE, LAB_PHONE_READY, LAB_PHONE_WAITING, LAB_PHONE_RETRY,
    LAB_PHONE_UNPLUGGED, LAB_PHONE_DETECTING, LAB_PHONE_CONNECTING,
    LAB_PHONE_ENDED, LAB_PHONE_INTERRUPTED, LAB_PHONE_STORAGE, LAB_PHONE_ERROR
};
enum LabPlayback { LAB_UNREPORTED, LAB_STOPPED, LAB_PLAYING, LAB_PAUSED };
typedef struct {
    char title[256], artist[256];
    int battery, call; /* Battery is -1 when absent. Calls never store a contact or number. */
} LabPhoneInfo;
enum LabPlayer { LAB_NO_PLAYER, LAB_USB_READY, LAB_USB_MISSING, LAB_PLAYER_ERROR };
typedef struct {
    int x, y, width, height;
} LabRect;
typedef struct {
    LabRect bounds;
    const char *label;
    int selected; /* -1 for a momentary button, 0 or 1 for a selectable button. */
} LabControl;

void lab_reset(void);
void lab_set_phone(enum LabPhone phone, unsigned phone_keys, enum LabPlayback playback);
void lab_set_phone_info(const LabPhoneInfo *info);
void lab_set_player(enum LabPlayer player);
enum UsbRoute { USB_ABSENT, USB_UNAVAILABLE, USB_SELECT, USB_PENDING, USB_ROUTED };
enum UsbRoute lab_usb_route(void);
void lab_set_usb(const LocalAudioStatus *status, const char *(*title)(int));
int lab_set_audio(const MicomAudio *audio, int enabled, int status);
int lab_set_vehicle(const Vehicle *vehicle);
int lab_set_banner(int visible);
int lab_set_bluetooth(const Bluetooth *bt);
int lab_bluetooth_call(void);
int lab_bluetooth_ringing(void);
int lab_bluetooth_source(void); /* MicomManager reports Bluetooth audio as the source. */
int lab_set_clock(unsigned hours, unsigned minutes);
void lab_show_radio(void);
void lab_micom_event(unsigned code, unsigned value);
LabRequest lab_key(unsigned key, int projected);
int lab_press(int x, int y);
int lab_move(int x, int y);
int lab_cancel(void);
LabRequest lab_release(int x, int y);
void lab_draw(unsigned short *pixels);
int lab_control(int index, LabControl *control);
int lab_volume(void);
int lab_night(void);
int lab_standby(void);
int lab_silent(void);
