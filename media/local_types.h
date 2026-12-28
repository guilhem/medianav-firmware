/* SPDX-License-Identifier: MIT */
/* Local audio UI model, usable on the host without windows.h. */
#pragma once

enum LocalState { LOCAL_STOPPED, LOCAL_PLAYING, LOCAL_PAUSED };
enum LocalError {
    LOCAL_OK, LOCAL_NO_MEDIA, LOCAL_NO_TRACKS, LOCAL_BAD_FILE, LOCAL_READ_ERROR, LOCAL_OUTPUT_ERROR
};
enum LocalRepeat { LOCAL_REPEAT_OFF, LOCAL_REPEAT_ALL, LOCAL_REPEAT_ONE };

/* Only int-sized members: the player compares two of these byte for byte. */
typedef struct {
    int state, error, repeat, shuffle;
    int track, count; /* track is -1 when none has been chosen. */
    unsigned elapsed_ms, duration_ms;
    int partial; /* Nonzero when a limit left some of the stick out of the list. */
    int scanning;
} LocalAudioStatus;
