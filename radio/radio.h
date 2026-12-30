/* SPDX-License-Identifier: MIT */
#pragma once

enum {
    RADIO_PRESETS = 12, RADIO_LIST = 36, RADIO_SLOTS = RADIO_PRESETS + RADIO_LIST,
    RADIO_LABEL = 12, RADIO_PS = 8 * 2 + 1, RADIO_RT = 64 * 2 + 1, RADIO_NAME = 16 * 2 + 1
};

typedef struct {
    unsigned khz; /* Zero when unavailable. Strings are NUL-terminated UTF-8. */
    char ps[RADIO_PS], text[RADIO_RT];
} RadioStation;

int radio_valid(int band, unsigned khz);
void radio_frequency(char label[RADIO_LABEL], unsigned khz, char decimal);
