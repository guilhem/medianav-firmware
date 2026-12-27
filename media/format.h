/* SPDX-License-Identifier: MIT */
/* Says from its content whether a file holds audio the player supports. DirectShow
   accepts some files it cannot play and builds video renderers for video files,
   so nothing reaches it without passing here. */
#pragma once
#include <stdint.h>

enum FormatResult { FORMAT_OK, FORMAT_UNSUPPORTED, FORMAT_IO_ERROR };

/* Reads exactly size bytes at offset. Returns zero on failure. */
typedef int (*FormatRead)(void *context, uint32_t offset, void *out, uint32_t size);

/* Accepts PCM (plain or extensible) and Microsoft ADPCM WAV, MPEG audio layer III
   and audio-only Windows Media Audio 1 and 2. */
enum FormatResult format_check(FormatRead read, void *context, uint32_t size);
