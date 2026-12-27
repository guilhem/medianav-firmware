/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>

enum { VIDEO_WIDTH = 800, VIDEO_HEIGHT = 480 };

/* Convert one tightly packed, limited-range BT.601 I420 frame to top-down RGB565. */
void rgb565(const uint8_t *yuv, uint16_t *dst);
