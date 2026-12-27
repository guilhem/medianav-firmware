/* SPDX-License-Identifier: MIT */
#pragma once

typedef struct VideoDecoder VideoDecoder;

enum VideoResult { VIDEO_ERROR, VIDEO_FRAME, VIDEO_WAIT };

VideoDecoder *video_open(void); /* NULL on allocation failure. */
void video_close(VideoDecoder *decoder); /* Accepts NULL. */
/* 1 when ready for a new IDR. Discards the stored SPS and PPS. */
int video_reset(VideoDecoder *decoder);

/* One trusted, complete, writable Annex B message per call: an access unit,
 * or SPS/PPS codec configuration alone. Playback starts at an IDR whose SPS
 * and PPS came in the same access unit or in earlier configuration.
 * Use limited-range BT.601 Baseline video.
 * Supply 800 x 480 top-down, tightly packed RGB565 output pixels.
 * VIDEO_FRAME: one frame rendered. VIDEO_WAIT: pixels untouched, either
 * configuration was stored or a non-IDR picture preceding the first IDR was
 * dropped. An unsupported SPS is rejected when an IDR activates it.
 * On VIDEO_ERROR, reset before resuming. */
enum VideoResult video_decode(VideoDecoder *decoder, unsigned char *data,
                              unsigned size, unsigned short *pixels);
