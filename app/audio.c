/* SPDX-License-Identifier: MIT */
#include "audio.h"

/* Only scalar audio requests to the Windows CE manager. No serial commands. */
int audio_request(AudioCommand *c, enum LabAction action, MicomAudio a, unsigned now)
{
    if (c->status == 1 || a.source < 0 || a.source > 9)
        return 0;
    AudioCommand next = {.started = now, .status = 1};
    switch (action) {
    case LAB_SOURCE_FM:
    case LAB_SOURCE_AUX:
    case LAB_SOURCE_USB:
        next.code = 0x64;
        next.value = action == LAB_SOURCE_FM ? 0 : action == LAB_SOURCE_AUX ? 1 : 2;
        if ((unsigned)a.source == next.value) {
            if (a.source != 0 || a.band != 1)
                return 0;
            next.code = 0x65;
        }
        break;
    case LAB_VOLUME_DOWN:
    case LAB_VOLUME_UP:
        if (a.volume < 0 || a.volume > 31)
            return 0;
        next.code = 0x72;
        next.value = a.volume + (action == LAB_VOLUME_UP ? 1 : -1);
        if (next.value > 31)
            return 0;
        break;
    case LAB_FM_DOWN:
    case LAB_FM_UP:
        if (a.source || a.band || a.khz < 87500 || a.khz > 108000 || a.khz % 50)
            return 0;
        next.code = 0x6f;
        if (action == LAB_FM_UP)
            next.value = a.khz == 108000 ? 87500 : a.khz + 50;
        else
            next.value = a.khz == 87500 ? 108000 : a.khz - 50;
        break;
    default:
        return 0;
    }
    *c = next;
    return 1;
}

void audio_update(AudioCommand *c, MicomAudio a, unsigned now)
{
    if (a.source < 0) {
        c->status = 0;
        return;
    }
    if (!c->status)
        return;
    if ((c->code == 0x64 && (unsigned)a.source == c->value && (c->value || !a.band)) ||
        (c->code == 0x65 && !a.source && !a.band) ||
        (c->code == 0x72 && (unsigned)a.volume == c->value) ||
        (c->code == 0x6f && !a.source && !a.band && a.khz == c->value))
        c->status = 0;
    else if (now - c->started >= 2500)
        c->status = -1;
}
