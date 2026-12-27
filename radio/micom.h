/* SPDX-License-Identifier: MIT */
#pragma once

#include "radio.h"

enum { MICOM_SIZE = 0xb78, MICOM_LIGHTS = 2, MICOM_IGNITION = 4 };
enum MicomResult { MICOM_RETRY = -1, MICOM_UNAVAILABLE, MICOM_OK };
enum Setting {
    AUTO_VOLUME, FADER, BALANCE, BASS, MID, TREBLE, RDS, TRAFFIC, REGIONAL, SETTING_COUNT
};

/* A snapshot of one band. Presets precede the scan results in manager order. */
typedef struct {
    int source, volume, band, preset, listed, scanning, progress;
    int setting[SETTING_COUNT]; /* Manager bytes, -1 if invalid. Tone centre is 128. */
    RadioStation station;
    char name[RADIO_SLOTS][RADIO_NAME];
    char frequency[RADIO_LIST][RADIO_NAME];
} MicomAudio;

int micom_flags(const volatile unsigned char *map, unsigned size);
enum MicomResult micom_audio(MicomAudio *out, const volatile unsigned char *map, unsigned size);
