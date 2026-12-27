/* SPDX-License-Identifier: MIT */
#ifndef RADIO_H
#define RADIO_H

enum { RADIO_PRESETS = 3, RADIO_LABEL = 10, RADIO_PS = 8 * 2 + 1, RADIO_RT = 64 * 2 + 1 };

/* A complete update, in kHz and UTF-8. Zero kHz clears the display. */
typedef struct {
    unsigned khz;
    char ps[RADIO_PS], text[RADIO_RT];
} RadioStation;

typedef struct {
    const RadioStation *station;
    char label[RADIO_PS + RADIO_LABEL];
} RadioPreset;

typedef struct {
    int preset; /* -1 when following a read-only tuner. */
    RadioStation received;
    RadioPreset presets[RADIO_PRESETS];
} Radio;

void radio_reset(Radio *radio);
void radio_select(Radio *radio, int preset);
void radio_observe(Radio *radio, const RadioStation *station);
const RadioStation *radio_current(const Radio *radio);
void radio_frequency(char label[RADIO_LABEL], unsigned khz);

#endif
