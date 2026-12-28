/* SPDX-License-Identifier: MIT */
#include "audio.h"

/* Convert only known user actions to scalar manager requests. No serial commands. */
int audio_request(AudioCommand *c, LabRequest request, const MicomAudio *a, unsigned now)
{
    if (c->status == 1 || (unsigned)a->source > 9 || (unsigned)a->band > 1)
        return 0;
    int arg = request.value;
    int radio = a->source == 0 && radio_valid(a->band, a->station.khz);
    if (a->scanning && request.kind != LAB_STOP_SCAN && request.kind != LAB_VOLUME)
        return 0;
    AudioCommand next = {.started = now, .status = 1, .band = a->band,
                         .setting = -1, .previous = a->station.khz};
    switch (request.kind) {
    case LAB_SOURCE:
        if ((unsigned)arg > SRC_BLUETOOTH)
            return 0;
        next.code = 0x64;
        next.value = arg <= SRC_AM ? 0 : arg == SRC_AUX ? 1 : arg == SRC_USB ? 2 : 5;
        if (!next.value)
            next.band = arg == SRC_AM;
        if ((unsigned)a->source == next.value) {
            if (a->source || a->band == next.band)
                return 0;
            next.code = 0x65;
            next.value = next.band;
        }
        break;
    case LAB_VOLUME:
    case LAB_SILENCE:
    case LAB_RESTORE:
        if ((unsigned)a->volume > 31)
            return 0;
        next.code = 0x72;
        if (request.kind == LAB_VOLUME) {
            if (arg != 1 && arg != -1)
                return 0;
            next.value = a->volume + arg;
        } else if (request.kind == LAB_RESTORE) {
            if (a->volume || arg <= 0)
                return 0;
            next.value = arg;
        }
        if (next.value > 31 || next.value == (unsigned)a->volume)
            return 0;
        break;
    case LAB_STEP:
    case LAB_SEEK:
        if (!radio || (arg != 1 && arg != -1))
            return 0;
        if (request.kind == LAB_SEEK || a->band) {
            /* The manager handles the two non-contiguous AM ranges. */
            next.code = request.kind == LAB_SEEK ? 0x6a : 0x6b;
            next.value = arg < 0;
        } else {
            next.code = 0x6f;
            unsigned khz = a->station.khz;
            next.value = arg > 0 ? (khz == 108000 ? 87500 : khz + 50) :
                                   (khz == 87500 ? 108000 : khz - 50);
        }
        break;
    case LAB_SCAN:
        if (!radio)
            return 0;
        next.code = 0x6d;
        break;
    case LAB_STOP_SCAN:
        if (a->source || !a->scanning || (unsigned)a->progress > 9)
            return 0;
        next.code = 0x6e;
        break;
    case LAB_STORE:
        if (!radio || (unsigned)arg >= RADIO_PRESETS || (a->preset == arg && a->name[arg][0]))
            return 0;
        next.code = 0x70;
        next.value = arg;
        break;
    case LAB_RECALL:
        if (a->source || (unsigned)arg >= RADIO_SLOTS || !a->name[arg][0] ||
            (arg < RADIO_PRESETS ? a->preset == arg : a->listed == arg - RADIO_PRESETS))
            return 0;
        next.code = 0x6f;
        next.value = arg;
        break;
    case LAB_LESS:
    case LAB_MORE: {
        if ((unsigned)arg >= SETTING_COUNT)
            return 0;
        int min = arg > AUTO_VOLUME && arg < RDS ? 123 : 0;
        int max = arg == AUTO_VOLUME ? 5 : arg < RDS ? 133 : 1;
        int current = a->setting[arg];
        if (current < min || current > max)
            return 0;
        int target = current + (request.kind == LAB_MORE ? 1 : -1);
        if (target < min || target > max)
            return 0;
        next.setting = arg;
        next.code = arg < RDS ? 0x77 + arg : 0x81 + arg - RDS;
        next.value = target;
        break;
    }
    default:
        return 0;
    }
    *c = next;
    return 1;
}

static int matches(const AudioCommand *c, const MicomAudio *a)
{
    if (c->setting >= 0)
        return a->setting[c->setting] == (int)c->value;
    if (c->code == 0x72)
        return a->volume == (int)c->value;
    if (c->code == 0x64 && c->value)
        return a->source == (int)c->value;
    if (a->source || a->band != c->band)
        return 0;
    unsigned khz = a->station.khz;
    switch (c->code) {
    case 0x64:
    case 0x65:
        return 1;
    case 0x6a:
    case 0x6b:
        return khz && khz != c->previous;
    case 0x6d:
        return a->scanning;
    case 0x6e:
        return !a->scanning;
    case 0x6f:
        if (c->value >= RADIO_SLOTS)
            return khz == c->value;
        return khz && (c->value < RADIO_PRESETS ? a->preset == (int)c->value :
                       a->listed == (int)c->value - RADIO_PRESETS);
    case 0x70:
        return khz == c->previous && a->preset == (int)c->value && a->name[c->value][0];
    }
    return 0;
}

void audio_update(AudioCommand *c, const MicomAudio *a, unsigned now)
{
    if (!c->status)
        return;
    if (a->source < 0 || matches(c, a))
        c->status = 0;
    else if (now - c->started >= (c->code == 0x6a ? 10000u : 2500u))
        c->status = -1;
}
