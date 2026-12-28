/* SPDX-License-Identifier: MIT */
#ifndef RASTER_H
#define RASTER_H

#include "dashboard.h"

typedef unsigned short Color;
enum Font { CAPTION, BODY, BUTTON, TITLE, DISPLAY };

#define RGB(r, g, b) ((Color)(((r) >> 3) << 11 | ((g) >> 2) << 5 | ((b) >> 3)))

void raster_begin(Color *pixels);
void fill(LabRect rect, Color color);
void round_fill(LabRect rect, int radius, Color color);
void disk(int x, int y, int radius, Color color);
void ring(int x, int y, int radius, int stroke, Color color);
void line(int x, int y, int to_x, int to_y, int stroke, Color color);
void text(int x, int baseline, enum Font face, const char *label, Color color);
int text_width(enum Font face, const char *label);
void fit_text(int x, int baseline, int width, enum Font face, const char *label, Color ink);
const char *text_line(int x, int baseline, int width, enum Font face, const char *label, Color color);

#endif
