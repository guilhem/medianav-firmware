/* SPDX-License-Identifier: MIT */
/* Bounded track list with play order. No allocation and no platform calls. */
#pragma once
#include <stdint.h>

enum { LIBRARY_TRACKS = 128, LIBRARY_NAME = 256, LIBRARY_TITLE = 48 };

typedef struct {
    uint16_t name[LIBRARY_NAME]; /* UTF-16 file name, without directory. */
    char title[LIBRARY_TITLE];   /* UTF-8, without the extension. */
} Track;

typedef struct {
    Track tracks[LIBRARY_TRACKS]; /* Sorted by name, ignoring ASCII case. */
    unsigned char order[LIBRARY_TRACKS];
    int count, current; /* current is -1 when none has been chosen. */
} Library;

void library_clear(Library *library);
/* Returns nonzero if added. Only .mp3, .wav and .wma file names fit, without
   any directory part and not starting with a dot. */
int library_add(Library *library, const uint16_t *name);
/* Rebuilds the play order. A shuffled order starts at the current track. */
void library_shuffle(Library *library, int on, uint32_t seed);
/* The track before (-1) or after (+1) the current one, or -1 past an end without wrap. */
int library_step(const Library *library, int direction, int wrap);
