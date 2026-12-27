/* SPDX-License-Identifier: MIT */
#include "rgb565.h"

static int clip(int v)
{
    return v < 0 ? 0 : v > 255 ? 255 : v;
}

/* For all byte values the BT.601 components fit in [-277, 534]. Add a
   multiple of eight to index 1024 levels without changing quantization. */
enum { BIAS = 384 };
typedef struct {
    int luma[256];
    uint16_t red[128], green[256], blue[128];
} Colors;

static uint16_t pixel(const Colors *colors, uint8_t y, int red, int green, int blue)
{
    int c = colors->luma[y];
    return colors->red[(c + red) >> 11] | colors->green[(c + green) >> 10] |
           colors->blue[(c + blue) >> 11];
}

void rgb565(const uint8_t *yuv, uint16_t *dst)
{
    const uint8_t *u = yuv + VIDEO_WIDTH * VIDEO_HEIGHT;
    const uint8_t *v = u + VIDEO_WIDTH * VIDEO_HEIGHT / 4;

    /* Fold clipping, quantization and RGB565 packing into 2 KiB of frame-local tables. */
    Colors colors;
    for (int i = 0; i < 256; i++) {
        colors.luma[i] = 298 * (i - 16) + 128 + (BIAS << 8);
        colors.green[i] = (clip(4 * i - BIAS) >> 2) << 5;
    }
    for (int i = 0; i < 128; i++) {
        colors.blue[i] = clip(8 * i - BIAS) >> 3;
        colors.red[i] = colors.blue[i] << 11;
    }

    /* A 2 x 2 block in I420 shares one chroma sample. */
    for (unsigned y = 0; y < VIDEO_HEIGHT; y += 2) {
        for (unsigned x = 0; x < VIDEO_WIDTH; x += 2) {
            int d = *u++ - 128, e = *v++ - 128;
            int red = 409 * e, green = -100 * d - 208 * e, blue = 516 * d;
            dst[x] = pixel(&colors, yuv[x], red, green, blue);
            if (yuv[x] == yuv[x + 1] && yuv[x] == yuv[x + VIDEO_WIDTH] &&
                yuv[x] == yuv[x + VIDEO_WIDTH + 1]) {
                dst[x + 1] = dst[x + VIDEO_WIDTH] = dst[x + VIDEO_WIDTH + 1] = dst[x];
                continue;
            }
            dst[x + 1] = pixel(&colors, yuv[x + 1], red, green, blue);
            dst[x + VIDEO_WIDTH] = pixel(&colors, yuv[x + VIDEO_WIDTH], red, green, blue);
            dst[x + VIDEO_WIDTH + 1] = pixel(&colors, yuv[x + VIDEO_WIDTH + 1], red, green, blue);
        }
        dst += 2 * VIDEO_WIDTH;
        yuv += 2 * VIDEO_WIDTH;
    }
}
