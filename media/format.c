/* SPDX-License-Identifier: MIT */
#include "format.h"
#include <string.h>

enum { CHUNKS = 64, PADDING = 4096, ASF_HEADER = 4 << 20 };

typedef struct {
    FormatRead read;
    void *context;
    uint32_t size;
} Source;

/* A range past the end is an unsupported file; a failed read is not. */
static enum FormatResult take(const Source *s, uint32_t at, void *out, uint32_t size)
{
    if (at > s->size || size > s->size - at)
        return FORMAT_UNSUPPORTED;
    return s->read(s->context, at, out, size) ? FORMAT_OK : FORMAT_IO_ERROR;
}
#define TAKE(at, out, size) \
    do { \
        enum FormatResult taken = take(s, at, out, size); \
        if (taken) \
            return taken; \
    } while (0)

static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t le32(const uint8_t *p) { return le16(p) | le16(p + 2) << 16; }

static enum FormatResult wave(const Source *s)
{
    static const uint8_t pcm_subformat[16] = {1, 0, 0, 0, 0, 0, 0x10, 0,
                                              0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
    uint8_t b[40];
    uint32_t at = 12, block = 0;

    TAKE(4, b, 4);
    if (le32(b) > s->size - 8)
        return FORMAT_UNSUPPORTED;
    for (int chunk = 0; chunk < CHUNKS; ++chunk) {
        TAKE(at, b, 8);
        uint32_t length = le32(b + 4);
        if (length > s->size - at - 8)
            break;
        if (!memcmp(b, "data", 4)) /* Whole blocks, after a supported fmt chunk. */
            return block && length && !(length % block) ? FORMAT_OK : FORMAT_UNSUPPORTED;
        if (memcmp(b, "fmt ", 4)) {
            at += 8 + length + (length & 1);
            continue;
        }
        if (length < 16)
            break;
        TAKE(at + 8, b, 16);
        uint32_t tag = le16(b), channels = le16(b + 2), rate = le32(b + 4), bits = le16(b + 14);
        block = le16(b + 12);
        int pcm = tag == 1 && (bits == 8 || bits == 16 || bits == 24);
        int adpcm = 0;
        if (!le32(b + 8)) /* Average byte rate. */
            break;
        if (tag == 2 && bits == 4 && length >= 22) {
            /* Extension: samples per block, coefficient count (7 are standard), 4-byte pairs. */
            TAKE(at + 8, b, 22);
            uint32_t extra = le16(b + 16), pairs = le16(b + 20);
            adpcm = extra <= length - 18 && le16(b + 18) && pairs >= 7 && extra >= 4 + 4 * pairs;
        }
        if (tag == 0xfffe && (bits == 16 || bits == 24) && length >= 40) {
            TAKE(at + 8, b, 40);
            pcm = !memcmp(b + 24, pcm_subformat, 16);
        }
        /* Each ADPCM block starts with a 7-byte header per channel. */
        if (!((pcm && block == channels * bits / 8) || (adpcm && block > 7 * channels)) ||
            (channels != 1 && channels != 2) || rate < 8000 || rate > 48000)
            break;
        at += 8 + length + (length & 1);
    }
    return FORMAT_UNSUPPORTED;
}

/* The length of the layer III frame that starts with these bytes, or 0. */
static uint32_t frame_length(const uint8_t *h)
{
    static const uint16_t kbps1[15] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320};
    static const uint16_t kbps2[15] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160};
    static const uint16_t hz1[3] = {44100, 48000, 32000};
    unsigned version = h[1] >> 3 & 3, layer = h[1] >> 1 & 3; /* 3 is MPEG-1; layer 1 is III. */
    unsigned bitrate = h[2] >> 4, rate = h[2] >> 2 & 3;

    if (h[0] != 0xff || (h[1] & 0xe0) != 0xe0 || version == 1 || layer != 1 || !bitrate ||
        bitrate == 15 || rate == 3)
        return 0;
    uint32_t hz = hz1[rate] >> (version == 3 ? 0 : version == 2 ? 1 : 2);
    uint32_t bits = version == 3 ? 144000u * kbps1[bitrate] : 72000u * kbps2[bitrate];
    return bits / hz + (h[2] >> 1 & 1);
}

static enum FormatResult mpeg(const Source *s)
{
    uint8_t b[10], next[4];
    uint32_t at = 0;

    for (int tag = 0; tag < 4; ++tag) { /* ID3v2 tags, cover art included. */
        TAKE(at, b, 10);
        if (memcmp(b, "ID3", 3))
            break;
        if ((b[6] | b[7] | b[8] | b[9]) & 0x80)
            return FORMAT_UNSUPPORTED;
        uint32_t length = (uint32_t)b[6] << 21 | (uint32_t)b[7] << 14 | (uint32_t)b[8] << 7 | b[9];
        length += b[5] & 0x10 ? 20 : 10;
        if (length > s->size - at)
            return FORMAT_UNSUPPORTED;
        at += length;
    }
    for (uint32_t end = at + PADDING; at < end; ++at) {
        TAKE(at, b, 1);
        if (b[0])
            break;
    }
    TAKE(at, b, 4);
    uint32_t length = frame_length(b);
    if (!length)
        return FORMAT_UNSUPPORTED;
    if (length >= s->size - at || s->size - at - length < 4)
        return FORMAT_OK; /* One frame, possibly cut short. */
    TAKE(at + length, next, 4);
    /* Two frames in a row, or one before the ID3v1 tag. */
    return (frame_length(next) && !((next[1] ^ b[1]) & 0xfe) && !((next[2] ^ b[2]) & 0x0c)) ||
           !memcmp(next, "TAG", 3) ? FORMAT_OK : FORMAT_UNSUPPORTED;
}

static const uint8_t asf_header[16] = {0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
                                       0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
static const uint8_t asf_stream[16] = {0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11,
                                       0x8e, 0xe6, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t asf_audio[16] = {0x40, 0x9e, 0x69, 0xf8, 0x4d, 0x5b, 0xcf, 0x11,
                                      0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};
static const uint8_t asf_video[16] = {0xc0, 0xef, 0x19, 0xbc, 0x4d, 0x5b, 0xcf, 0x11,
                                      0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};

static enum FormatResult asf(const Source *s)
{
    uint8_t b[512];
    int audio = 0;

    TAKE(0, b, 30);
    uint32_t end = le32(b + 16);
    if (le32(b + 20) || end < 30 || end > s->size || end > ASF_HEADER)
        return FORMAT_UNSUPPORTED;

    /* A video stream can also be declared inside the header extension. */
    for (uint32_t at = 30; at + 16 <= end; at += sizeof b - 15) {
        uint32_t count = end - at < sizeof b ? end - at : (uint32_t)sizeof b;
        TAKE(at, b, count);
        for (uint32_t i = 0; i + 16 <= count; ++i)
            if (!memcmp(b + i, asf_video, 16))
                return FORMAT_UNSUPPORTED;
    }

    for (uint32_t at = 30; end - at >= 24;) {
        TAKE(at, b, 24);
        uint32_t length = le32(b + 16);
        if (le32(b + 20) || length < 24 || length > end - at)
            return FORMAT_UNSUPPORTED;
        if (!memcmp(b, asf_stream, 16)) {
            /* Stream type, then 38 bytes further the 18-byte WAVEFORMATEX. */
            if (length < 96)
                return FORMAT_UNSUPPORTED;
            TAKE(at + 24, b, 72);
            uint32_t tag = le16(b + 54), channels = le16(b + 56), rate = le32(b + 58);
            uint32_t specific = le32(b + 40); /* WAVEFORMATEX and its extension. */
            if (specific < 18 || specific > length - 78 || le16(b + 70) > specific - 18 ||
                !le32(b + 62))
                return FORMAT_UNSUPPORTED;
            if (memcmp(b, asf_audio, 16) || (tag != 0x160 && tag != 0x161) ||
                (channels != 1 && channels != 2) || rate < 8000 || rate > 48000 || !le16(b + 66))
                return FORMAT_UNSUPPORTED;
            audio = 1;
        }
        at += length;
    }
    return audio ? FORMAT_OK : FORMAT_UNSUPPORTED;
}

enum FormatResult format_check(FormatRead read, void *context, uint32_t size)
{
    const Source source = {read, context, size}, *s = &source;
    uint8_t b[16];

    TAKE(0, b, size < sizeof b ? size : (uint32_t)sizeof b);
    if (size < sizeof b)
        return FORMAT_UNSUPPORTED;
    if (!memcmp(b, "RIFF", 4))
        return memcmp(b + 8, "WAVE", 4) ? FORMAT_UNSUPPORTED : wave(s);
    if (!memcmp(b, asf_header, 16))
        return asf(s);
    return mpeg(s);
}
