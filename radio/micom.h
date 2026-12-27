/* SPDX-License-Identifier: MIT */
#ifndef RADIO_MICOM_H
#define RADIO_MICOM_H

#include "radio.h"

enum { MICOM_SIZE = 0xb78 };
enum MicomResult { MICOM_RETRY = -1, MICOM_UNAVAILABLE, MICOM_FM };
enum { MICOM_LIGHTS = 2, MICOM_IGNITION = 4 };
typedef struct {
    int source, volume, band;
    unsigned khz;
} MicomAudio;

/* Negative if the manager is missing or the flags changed during the sample. */
int micom_flags(const volatile unsigned char *map, unsigned size);
enum MicomResult micom_decode(RadioStation *out, const volatile unsigned char *map, unsigned size);

int micom_audio(MicomAudio *out, const volatile unsigned char *map, unsigned size);

#endif
