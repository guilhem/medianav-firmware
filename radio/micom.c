/* SPDX-License-Identifier: MIT */
#include "micom.h"

/* Observed Media Nav Evolution 9.1.3 layout. See the MediaNav Lab radio notes. */
enum { BAND = 4, KHZ = 8, RDS = 0xa8c, CHARSET = 0xa96, PS = 0xa97, RT = 0xaa3 };

/* The dashboard font supports printable ASCII and these French letters. */
static char *letter(char *dst, unsigned byte, unsigned charset)
{
    static const unsigned char latin[] = {
        [0x81] = 0xe0, [0x82] = 0xe9, [0x83] = 0xe8, [0x89] = 0xf9, [0x8b] = 0xc7,
        [0x90] = 0xe2, [0x92] = 0xea, [0x93] = 0xeb, [0x94] = 0xee, [0x95] = 0xef,
        [0x96] = 0xf4, [0x98] = 0xfb, [0x99] = 0xfc, [0x9b] = 0xe7,
        [0xc1] = 0xc0, [0xc2] = 0xc9,
    };
    if ((byte >= 32 && byte <= 0x5d) || (byte >= 0x61 && byte <= 0x7d)) {
        *dst++ = (char)byte;
    } else if (byte < sizeof latin && latin[byte] && (!charset || byte < 0xc0)) {
        *dst++ = (char)0xc3;
        *dst++ = (char)(latin[byte] - 0x40);
    } else {
        *dst++ = '?';
    }
    return dst;
}

static void decode_field(char *dst, const unsigned char *src, unsigned length, unsigned charset)
{
    char *start = dst;
    int space = 0;
    for (unsigned i = 0; i < length && src[i] && src[i] != '\r'; i++) {
        if (src[i] <= ' ') {
            space = dst != start;
            continue;
        }
        if (space)
            *dst++ = ' ';
        space = 0;
        dst = letter(dst, src[i], charset);
    }
    *dst = 0;
}

int micom_audio(MicomAudio *out, const volatile unsigned char *map, unsigned size)
{
    enum { SOURCE = 0xaec, VOLUME = 0xaee };
    *out = (MicomAudio){.source = -1, .volume = -1};
    if (!map || size != MICOM_SIZE)
        return 0;
    unsigned source = map[SOURCE], volume = map[VOLUME], band = map[BAND];
    if (source != map[SOURCE] || volume != map[VOLUME] || band != map[BAND] ||
        source > 9 || band > 1)
        return 0;
    out->source = source;
    out->volume = volume <= 31 ? (int)volume : -1;
    out->band = band;
    return 1;
}

int micom_flags(const volatile unsigned char *map, unsigned size)
{
    if (!map || size != MICOM_SIZE)
        return -1;
    unsigned char flags = map[0xb00];
    if (map[0xb00] != flags)
        return -1;
    return flags & (MICOM_LIGHTS | MICOM_IGNITION);
}

enum MicomResult micom_decode(RadioStation *out, const volatile unsigned char *map, unsigned size)
{
    out->khz = 0;
    out->ps[0] = out->text[0] = 0;
    if (!map || size != MICOM_SIZE)
        return MICOM_UNAVAILABLE;

    /* Sample only the radio fields. Reject changes during a concurrent update. */
    unsigned char data[RT + 64 - RDS];
    unsigned char channel[8];
    for (unsigned i = 0; i < sizeof channel; i++)
        channel[i] = map[BAND + i];
    for (unsigned i = 0; i < sizeof data; i++)
        data[i] = map[RDS + i];
    for (unsigned i = 0; i < sizeof data; i++)
        if (data[i] != map[RDS + i])
            return MICOM_RETRY;
    for (unsigned i = 0; i < sizeof channel; i++)
        if (channel[i] != map[BAND + i])
            return MICOM_RETRY;

    const unsigned char *freq = channel + (KHZ - BAND);
    unsigned khz = freq[0] | freq[1] << 8 | freq[2] << 16 | (unsigned)freq[3] << 24;
    if (channel[0] || khz < 87500 || khz > 108000 || khz % 50 || data[0] > 1)
        return MICOM_UNAVAILABLE;
    out->khz = khz;
    if (data[0]) {
        decode_field(out->ps, data + (PS - RDS), 8, data[CHARSET - RDS]);
        decode_field(out->text, data + (RT - RDS), 64, data[CHARSET - RDS]);
    }
    return MICOM_FM;
}
