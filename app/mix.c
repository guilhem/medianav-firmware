/* SPDX-License-Identifier: MIT */
#include "mix.h"

enum MixMode mix_mode(const AudioMix *mix)
{
    if (mix->silent || mix->volume <= 0 || mix->volume > 10)
        return MIX_SILENT;
    if (mix->call || mix->bluetooth_call || mix->voice)
        return MIX_INTERRUPT;
    return mix->speech ? MIX_DUCK : MIX_NORMAL;
}

unsigned mix_gain(const AudioMix *mix, int media)
{
    /* CE device 0 measures about one dB per percentage point of the volume WORD. */
    static const unsigned percent[] = {0, 70, 80, 85, 90, 94, 96, 97, 98, 99, 100};
    enum MixMode mode = mix_mode(mix);
    if (mode == MIX_SILENT || (media && mode == MIX_INTERRUPT))
        return 0;
    unsigned level = percent[mix->volume];
    if (media && mode == MIX_DUCK)
        level -= 12;
    level = level * 65535 / 100;
    return level | (level << 16);
}
