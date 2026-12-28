/* SPDX-License-Identifier: MIT */
#pragma once

/* All inputs are current observations, never a stack of saved volumes. */
typedef struct {
    int volume, silent, call, voice, speech, bluetooth_call;
} AudioMix;

enum MixMode { MIX_NORMAL, MIX_DUCK, MIX_INTERRUPT, MIX_SILENT };
enum MixMode mix_mode(const AudioMix *mix);
unsigned mix_gain(const AudioMix *mix, int media);
