/* SPDX-License-Identifier: MIT */
#include "rgb565.h"
#include <stdio.h>

enum { PIXELS = VIDEO_WIDTH * VIDEO_HEIGHT };
_Static_assert(PIXELS / 4 >= 65536, "All chroma pairs must fit in one frame");
static uint8_t frame[PIXELS * 3 / 2];
static uint16_t result[PIXELS];

static int channel(int value)
{
    return value < 0 ? 0 : value >= 256 * 256 ? 255 : value / 256;
}

static uint16_t reference(int y, int u, int v)
{
    int luma = 298 * (y - 16) + 128;
    int r = channel(luma + 409 * (v - 128));
    int g = channel(luma - 100 * (u - 128) - 208 * (v - 128));
    int b = channel(luma + 516 * (u - 128));
    return (r / 8) * 2048 + (g / 4) * 32 + b / 8;
}

int main(void)
{
    uint8_t *u = frame + PIXELS, *v = u + PIXELS / 4;
    /* Each frame fits all 65,536 U/V pairs, plus flat and nearly flat blocks. */
    for (unsigned i = 0; i < PIXELS / 4; ++i) {
        u[i] = i & 255;
        v[i] = ((i >> 8) & 255) ^ u[i];
    }
    for (unsigned base = 0; base < 256; base += 4) {
        for (unsigned i = 0; i < PIXELS; ++i) {
            unsigned x = i % VIDEO_WIDTH, y = i / VIDEO_WIDTH;
            unsigned block = (y / 2) * (VIDEO_WIDTH / 2) + x / 2;
            unsigned position = 2 * (y % 2) + x % 2;
            frame[i] = base + (block < 65536 ? position : block % 4);
            /* Rotate a single contrasting pixel through half of the spare blocks. */
            if (block >= 65536 && block % 8 == position)
                frame[i] ^= 128;
        }
        rgb565(frame, result);
        for (unsigned i = 0; i < PIXELS; ++i) {
            unsigned x = i % VIDEO_WIDTH, y = i / VIDEO_WIDTH;
            unsigned block = (y / 2) * (VIDEO_WIDTH / 2) + x / 2;
            if (result[i] != reference(frame[i], u[block], v[block])) {
                fprintf(stderr, "RGB565 mismatch at (%u,%u) for YUV (%d,%d,%d)\n",
                        x, y, frame[i], u[block], v[block]);
                return 1;
            }
        }
    }
    puts("PASS: all 16,777,216 YUV colours and flat I420 blocks");
    return 0;
}
