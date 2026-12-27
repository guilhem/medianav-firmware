/* SPDX-License-Identifier: MIT */
#include "micom.h"

/* Observed Media Nav Evolution 9.1.3 layout. See the MediaNav Lab radio notes. */
enum {
    BAND = 4, KHZ = 8, BANK = 12, BANK_SIZE = 0x540, OPTIONS = 0xa8c,
    CHARSET = 0xa96, PS = 0xa97, RT = 0xaa3, SCAN = 0xae7, SOURCE = 0xaec,
    VOLUME = 0xaee, TONE = 0xaf3, END = 0xaf9
};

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

int micom_flags(const volatile unsigned char *map, unsigned size)
{
    if (!map || size != MICOM_SIZE)
        return -1;
    unsigned char flags = map[0xb00];
    if (map[0xb00] != flags)
        return -1;
    return flags & (MICOM_LIGHTS | MICOM_IGNITION);
}

/* Only sample the radio region. The writer takes no lock and can change bands
   while copying a station name, so verify all fields before publishing any. */
enum MicomResult micom_audio(MicomAudio *out, const volatile unsigned char *map, unsigned size)
{
    *out = (MicomAudio){.source = -1, .volume = -1, .band = -1, .preset = -1, .listed = -1};
    if (!map || size != MICOM_SIZE)
        return MICOM_UNAVAILABLE;
    unsigned char data[END];
    for (unsigned i = BAND; i < END; ++i)
        data[i] = map[i];
    for (unsigned i = BAND; i < END; ++i)
        if (map[i] != data[i])
            return MICOM_RETRY;
    if (data[SOURCE] > 9 || data[BAND] > 1)
        return MICOM_UNAVAILABLE;

    out->source = data[SOURCE];
    out->volume = data[VOLUME] <= 31 ? data[VOLUME] : -1;
    out->band = data[BAND];
    out->scanning = data[SCAN] == 1;
    out->progress = data[SCAN + 1];
    if (data[0xa93] < RADIO_PRESETS)
        out->preset = data[0xa93];
    if (data[0xa94] < RADIO_LIST)
        out->listed = data[0xa94];
    for (int i = 0; i < SETTING_COUNT; i++) {
        int value = i < RDS ? data[TONE + i] : data[OPTIONS + i - RDS];
        int valid = i == AUTO_VOLUME ? value <= 5 : i < RDS ? value >= 123 && value <= 133 : value <= 1;
        out->setting[i] = valid ? value : -1;
    }

    unsigned charset = data[CHARSET];
    const unsigned char *entry = data + BANK + out->band * BANK_SIZE;
    for (int i = 0; i < RADIO_SLOTS; i++) {
        decode_field(out->name[i], entry, 16, charset);
        entry += 16;
        if (i >= RADIO_PRESETS) {
            decode_field(out->frequency[i - RADIO_PRESETS], entry, 16, charset);
            entry += 16;
        }
    }

    const unsigned char *f = data + KHZ;
    unsigned khz = f[0] | f[1] << 8 | f[2] << 16 | (unsigned)f[3] << 24;
    if (radio_valid(out->band, khz)) {
        out->station.khz = khz;
        if (!out->band && out->setting[RDS] == 1) {
            decode_field(out->station.ps, data + PS, 8, charset);
            decode_field(out->station.text, data + RT, 64, charset);
        }
    }
    return MICOM_OK;
}
