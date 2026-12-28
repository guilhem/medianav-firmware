/* SPDX-License-Identifier: MIT */
/* Bounded track list with play order. No allocation and no platform calls. */
#pragma once
#include <stdint.h>

enum { LIBRARY_TRACKS = 128, LIBRARY_NAME = 256, LIBRARY_TITLE = 48 };

typedef struct {
    uint16_t name[LIBRARY_NAME]; /* UTF-16 path below the stick root, folders split by backslashes. */
    char title[LIBRARY_TITLE];   /* UTF-8 name without extension, then " (folder)" if nested. */
} Track;

typedef struct {
    Track tracks[LIBRARY_TRACKS];
    unsigned char sorted[LIBRARY_TRACKS]; /* List index to storage slot. */
    unsigned char order[LIBRARY_TRACKS];
    int count, current; /* current is -1 when none has been chosen. */
    int partial;        /* Some of the stick is not listed. */
} Library;

void library_clear(Library *library);
/* Returns nonzero if added. Only relative .mp3, .wav and .wma paths fit, with no
   empty part and none starting with a dot. A full list keeps the first ones in order. */
int library_add(Library *library, const uint16_t *path);
const Track *library_track(const Library *library, int index);
/* Orders folder paths as the track list does. A folder comes right before its subfolders. */
int library_compare_folders(const uint16_t *a, const uint16_t *b);
/* Rebuilds the play order. A shuffled order starts at the current track. */
void library_shuffle(Library *library, int on, uint32_t seed);
/* The track before (-1) or after (+1) the current one, or -1 past an end without wrap. */
int library_step(const Library *library, int direction, int wrap);
