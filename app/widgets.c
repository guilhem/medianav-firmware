/* SPDX-License-Identifier: MIT */
#include "view.h"

/* Original 24 px symbols. Coordinates are relative to the centre of the icon. */
static void path(int x, int y, Color ink, const signed char *points, unsigned size)
{
    for (unsigned i = 2; i < size; i += 2)
        line(x + points[i - 2], y + points[i - 1], x + points[i], y + points[i + 1], 2, ink);
}

#define STROKE(...) do { \
    static const signed char points[] = {__VA_ARGS__}; \
    path(x, y, ink, points, sizeof points); \
} while (0)

void icon(enum Icon symbol, int x, int y, Color ink)
{
    switch (symbol) {
    case NONE: break;
    case HOUSE:
        STROKE(-11,0, 0,-10, 11,0);
        STROKE(-8,-2, -8,9, -3,9, -3,2, 3,2, 3,9, 8,9, 8,-2);
        break;
    case RECEIVER:
        STROKE(-9,-5, 6,-11);
        STROKE(-10,-4, 10,-4, 10,9, -10,9, -10,-4);
        ring(x - 4, y + 2, 3, 2, ink);
        STROKE(2,1, 6,1);
        STROKE(2,5, 5,5);
        break;
    case PLAYER:
        ring(x, y, 11, 2, ink);
        STROKE(-2,-5, 5,0, -2,5, -2,-5);
        break;
    case SLIDERS:
        for (int i = -1; i < 2; ++i) {
            int dx = i ? -4 : 4;
            int cy = y + i * 8;
            line(x - 10, cy, x + dx - 3, cy, 2, ink);
            ring(x + dx, cy, 3, 2, ink);
            line(x + dx + 3, cy, x + 10, cy, 2, ink);
        }
        break;
    case SPEAKER:
    case MUTE:
        STROKE(-10,-4, -6,-4, 0,-9, 0,9, -6,4, -10,4, -10,-4);
        if (symbol == SPEAKER) {
            STROKE(4,-4, 6,-2, 6,2, 4,4);
            STROKE(7,-8, 10,-4, 11,0, 10,4, 7,8);
        } else {
            STROKE(4,-3, 10,3);
            STROKE(4,3, 10,-3);
        }
        break;
    case PAUSE:
        round_fill((LabRect){x - 7, y - 9, 5, 18}, 2, ink);
        round_fill((LabRect){x + 2, y - 9, 5, 18}, 2, ink);
        break;
    case RIGHT:
        STROKE(-10,0, 10,0);
        STROKE(2,-8, 10,0, 2,8);
        break;
    case MARK: {
        static const int height[] = {8, 18, 26, 14, 8};
        for (int i = 0; i < 5; ++i)
            round_fill((LabRect){x - 14 + i * 6, y - height[i] / 2, 4, height[i]}, 2, ink);
        break;
    }
    case BACK:
    case FORWARD:
        if (symbol == BACK) {
            STROKE(4,-8, -4,0, 4,8);
        } else {
            STROKE(-4,-8, 4,0, -4,8);
        }
        break;
    case POWER:
        STROKE(0,-11, 0,-1);
        STROKE(-5,-7, -8,-4, -9,0, -8,4, -6,7, -3,9, 3,9, 6,7, 8,4, 9,0, 8,-4, 5,-7);
        break;
    case PHONE:
        STROKE(-7,-10, 7,-10, 7,11, -7,11, -7,-10);
        STROKE(-2,7, 2,7);
        break;
    case HANDSET:
        STROKE(-10,-9, -5,-10, -2,-4, -5,-1, -3,2, 1,5, 4,2, 10,5, 9,10, 4,10,
               -2,7, -7,2, -10,-4, -10,-9);
        break;
    case HANGUP:
        STROKE(-11,4, -11,0, -6,-4, 0,-5, 6,-4, 11,0, 11,4, 6,4, 5,0, 0,-1, -5,0,
               -6,4, -11,4);
        break;
    case NEXT:
    case PREV: {
        int d = symbol == PREV ? -1 : 1;
        line(x + d * 8, y - 8, x + d * 8, y + 8, 3, ink);
        for (int i = -8; i <= 8; ++i)
            line(x - d * 8, y + i, x + d * (4 - (i < 0 ? -i : i) * 3 / 2), y + i, 1, ink);
        break;
    }
    case SEEK_UP:
    case SEEK_DOWN: {
        int d = symbol == SEEK_DOWN ? -1 : 1;
        for (int i = -9; i < 7; i += 10) {
            line(x + d * i, y - 8, x + d * (i + 8), y, 3, ink);
            line(x + d * i, y + 8, x + d * (i + 8), y, 3, ink);
        }
        break;
    }
    case PLUS:
    case MINUS:
        if (symbol == PLUS)
            line(x, y - 9, x, y + 9, 3, ink);
        line(x - 9, y, x + 9, y, 3, ink);
        break;
    case CHECK:
        STROKE(-8,0, -2,6, 9,-6);
        break;
    case MUSIC:
        STROKE(-6,6, -6,-6, 9,-10, 9,3);
        disk(x - 9, y + 6, 3, ink);
        disk(x + 6, y + 3, 3, ink);
        break;
    case BT:
        STROKE(-7,-7, 7,6, 0,11, 0,-11, 7,-6, -7,7);
        break;
    case SUN:
        ring(x, y, 6, 2, ink);
        for (int i = -1; i <= 1; i += 2) {
            line(x + i * 9, y, x + i * 11, y, 2, ink);
            line(x, y + i * 9, x, y + i * 11, 2, ink);
            for (int j = -1; j <= 1; j += 2)
                line(x + i * 7, y + j * 7, x + i * 8, y + j * 8, 2, ink);
        }
        break;
    case MOON:
        STROKE(-2,-10, -7,-8, -10,-3, -10,2, -7,7, -2,10, 3,10, 8,7, 10,2,
               5,3, 0,1, -3,-4, -2,-10);
        break;
    case CLOCK_FACE:
        ring(x, y, 11, 2, ink);
        STROKE(0,-6, 0,0, 5,3);
        break;
    case CAR:
        STROKE(-10,6, -10,0, -6,-7, 6,-7, 10,0, 10,6, -10,6);
        STROKE(-9,-1, 9,-1);
        STROKE(-8,7, -8,9);
        STROKE(8,7, 8,9);
        STROKE(-7,2, -5,2);
        STROKE(5,2, 7,2);
        break;
    case ROUTE:
        ring(x - 8, y + 7, 3, 2, ink);
        ring(x + 8, y - 7, 3, 2, ink);
        STROKE(-5,7, 7,7, 10,4, 10,3, 7,0, -7,0, -10,-3, -10,-4, -7,-7, 5,-7);
        break;
    case SYSTEM_INFO:
        ring(x, y, 11, 2, ink);
        disk(x, y - 5, 1, ink);
        STROKE(0,-1, 0,6);
        break;
    case TONE_BARS:
        STROKE(-8,1, -8,9);
        STROKE(-3,-8, -3,9);
        STROKE(3,-3, 3,9);
        STROKE(8,-5, 8,9);
        break;
    case AUTO_THEME:
        ring(x, y, 10, 2, ink);
        for (int i = 0; i < 10; ++i)
            for (int j = -9; j < 10; ++j)
                if (i * i + j * j <= 81)
                    fill((LabRect){x+i, y+j, 1, 1}, ink);
        break;
    case RELOAD:
        STROKE(9,-2, 7,-6, 2,-9, -3,-9, -8,-5, -10,0, -8,5, -3,9, 3,9, 8,5);
        STROKE(3,-2, 9,-2, 9,-8);
        break;
    case LIST:
        for (int i = -7; i <= 7; i += 7) {
            disk(x - 9, y + i, 1, ink);
            line(x - 3, y + i, x + 10, y + i, 2, ink);
        }
        break;
    case SAVE:
        STROKE(-7,10, -7,-10, 7,-10, 7,10, 0,5, -7,10);
        break;
    case SHUFFLE:
        STROKE(-10,-6, -6,-6, 5,6, 10,6);
        STROKE(-10,6, -6,6, 5,-6, 10,-6);
        STROKE(7,-9, 10,-6, 7,-3);
        STROKE(7,3, 10,6, 7,9);
        break;
    case REPEAT:
        STROKE(-10,1, -10,-5, -8,-7, 9,-7, 5,-11);
        STROKE(6,-3, 10,-7);
        STROKE(10,-1, 10,5, 8,7, -9,7, -5,11);
        STROKE(-6,3, -10,7);
        break;
    case STOP: round_fill((LabRect){x-8, y-8, 16, 16}, 3, ink); break;
    case USB:
        STROKE(-7,9, -7,-3, 7,-3, 7,9, -7,9);
        STROKE(-4,-3, -4,-10, 4,-10, 4,-3);
        break;
    case SCREEN:
        STROKE(-11,-7, 11,-7, 11,7, -11,7, -11,-7);
        STROKE(-4,10, 4,10);
        break;
    case GLOBE:
        ring(x, y, 11, 2, ink);
        STROKE(-10,0, 10,0);
        STROKE(0,-10, -4,-5, -4,5, 0,10, 4,5, 4,-5, 0,-10);
        break;
    }
}

void panel(LabRect r)
{
    round_fill(r, 18, p->surface);
}

void meter(LabRect r, int value, int maximum, Color ink)
{
    round_fill(r, r.height / 2, p->edge);
    if (maximum > 0 && value > 0) {
        if (value < maximum)
            r.width = r.width * value / maximum;
        if (r.width < r.height)
            r.width = r.height;
        round_fill(r, r.height / 2, ink);
    }
}

void centered(LabRect r, enum Font face, const char *label, Color ink)
{
    int width = text_width(face, label);
    while (width > r.width - 20 && face > BUTTON) {
        --face;
        width = text_width(face, label);
    }
    int baseline = r.y + r.height / 2 + (face == DISPLAY ? 16 : face == TITLE ? 9 : face == CAPTION ? 5 : 6);
    if (width > r.width - 16)
        fit_text(r.x + 8, baseline, r.width - 16, face, label, ink);
    else
        text(r.x + (r.width - width) / 2, baseline, face, label, ink);
}

void captioned(LabRect r, enum Icon symbol, enum Font face, const char *label, Color ink)
{
    int width = text_width(face, label);
    if (symbol == NONE || (*label && width + 40 > r.width)) {
        centered(r, face, label, ink);
        return;
    }
    int gap = width + 60 > r.width ? 28 : 34;
    int x = r.x + (r.width - width - (*label ? gap : 0)) / 2;
    icon(symbol, x + (*label ? 12 : 0), r.y + r.height / 2, ink);
    if (*label)
        text(x + gap, r.y + r.height / 2 + (face == TITLE ? 9 : 6), face, label, ink);
}
