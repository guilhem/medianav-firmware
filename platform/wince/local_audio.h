/* SPDX-License-Identifier: MIT */
/* MP3, WAV and WMA playback from the USB stick. Call everything from the UI thread. */
#pragma once
#include "local_types.h"

/* Start listing \\MD and its folders. The UI collects the result on a later tick. */
void local_audio_scan(void);
void local_audio_shutdown(void);
const LocalAudioStatus *local_audio_status(void);
/* UTF-8, empty for an index out of range. */
const char *local_audio_title(int index);
/* -1 resumes or starts the current track. */
void local_audio_play(int index);
void local_audio_toggle(void);
/* Releases the file and the audio output. A paused player still holds both, so
   call this, not toggle, before projection opens its own audio and on exit. */
void local_audio_stop(void);
/* +1 next, -1 previous. */
void local_audio_skip(int direction);
void local_audio_set_repeat(int repeat);
void local_audio_set_shuffle(int on);
/* Pass the port watcher's storage state every 100 ms. Returns nonzero when
   the status changed (elapsed time is reported once per second). */
int local_audio_tick(int mounted);
