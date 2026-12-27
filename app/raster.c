/* SPDX-License-Identifier: MIT */
#include "raster.h"

typedef struct {
    unsigned short start;
    signed char left, top;
    unsigned char width, height, advance;
} Glyph;

#include "../third_party/font/glyphs.inc"

typedef struct {
    const Glyph *glyphs;
    const unsigned char *runs;
} FontData;

static const FontData fonts[] = {
    {caption_glyphs, caption_runs}, {body_glyphs, body_runs},
    {button_glyphs, button_runs}, {title_glyphs, title_runs},
    {display_glyphs, display_runs},
};

static Color *frame;

void raster_begin(Color *pixels)
{
    frame = pixels;
}

void fill(LabRect rect, Color color)
{
    int right = rect.x + rect.width, bottom = rect.y + rect.height;
    int left = rect.x < 0 ? 0 : rect.x;
    int top = rect.y < 0 ? 0 : rect.y;

    if (right > LAB_WIDTH)
        right = LAB_WIDTH;
    if (bottom > LAB_HEIGHT)
        bottom = LAB_HEIGHT;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++)
            frame[y * LAB_WIDTH + x] = color;
}

void round_fill(LabRect rect, int radius, Color color)
{
    int inset = 0;

    fill((LabRect){rect.x, rect.y + radius, rect.width, rect.height - 2 * radius}, color);
    for (int row = radius - 1; row >= 0; row--) {
        int dy = radius - row - 1;
        while ((radius - inset - 1) * (radius - inset - 1) + dy * dy > radius * radius)
            inset++;
        fill((LabRect){rect.x + inset, rect.y + row, rect.width - 2 * inset, 1}, color);
        fill((LabRect){rect.x + inset, rect.y + rect.height - 1 - row,
                       rect.width - 2 * inset, 1}, color);
    }
}

void disk(int x, int y, int radius, Color color)
{
    round_fill((LabRect){x - radius, y - radius, 2 * radius + 1, 2 * radius + 1},
               radius + 1, color);
}

void ring(int cx, int cy, int radius, int stroke, Color color)
{
    int inner = (radius - stroke) * (radius - stroke);
    int outer = radius * radius;
    for (int y = -radius; y <= radius; y++) {
        for (int x = -radius; x <= radius; x++) {
            int distance = x * x + y * y;
            if (distance > inner && distance <= outer &&
                (unsigned)(cx + x) < LAB_WIDTH && (unsigned)(cy + y) < LAB_HEIGHT)
                frame[(cy + y) * LAB_WIDTH + cx + x] = color;
        }
    }
}

void line(int x, int y, int to_x, int to_y, int stroke, Color color)
{
    int sx = to_x > x ? 1 : -1, sy = to_y > y ? 1 : -1;
    int dx = (to_x - x) * sx, dy = (y - to_y) * sy;
    int error = dx + dy;

    for (;;) {
        int twice = 2 * error;
        fill((LabRect){x - stroke / 2, y - stroke / 2, stroke, stroke}, color);
        if (x == to_x && y == to_y)
            return;
        if (twice >= dy) {
            error += dy;
            x += sx;
        }
        if (twice <= dx) {
            error += dx;
            y += sy;
        }
    }
}

static Color blend(Color background, Color color, unsigned alpha)
{
    unsigned beta = 15 - alpha;
    unsigned red = ((color >> 11) * alpha + (background >> 11) * beta + 7) / 15;
    unsigned green = (((color >> 5) & 63) * alpha + ((background >> 5) & 63) * beta + 7) / 15;
    unsigned blue = ((color & 31) * alpha + (background & 31) * beta + 7) / 15;
    return (Color)(red << 11 | green << 5 | blue);
}

/* Decodes the UTF-8 character at *label and leaves *label on its last byte. */
static unsigned glyph_index(const char **label)
{
    const unsigned char *bytes = (const unsigned char *)*label;
    unsigned code = bytes[0];

    if ((code & 0xe0) == 0xc0 && (bytes[1] & 0xc0) == 0x80) {
        code = (code & 31) << 6 | (bytes[1] & 63);
        ++*label;
    }
    if (code >= 32 && code < 127)
        return code - 32;
    for (unsigned i = 0; i < sizeof accent_codes; i++)
        if (accent_codes[i] == code)
            return 95 + i;
    return '?' - 32;
}

int text_width(enum Font face, const char *label)
{
    int width = 0;
    for (; *label; label++)
        width += fonts[face].glyphs[glyph_index(&label)].advance;
    return width;
}

static void draw_line(int x, int baseline, enum Font face, const char *label, const char *end, Color color)
{
    const FontData *font = &fonts[face];

    for (; label != end && *label; label++) {
        const Glyph *glyph = &font->glyphs[glyph_index(&label)];
        const unsigned char *runs = font->runs + glyph->start;
        int left = x + glyph->left, gx = left;
        int gy = baseline + glyph->top, end = gy + glyph->height;

        while (gy < end && glyph->width) {
            unsigned run = *runs++;
            unsigned count = (run & 15) + 1, alpha = run >> 4;
            do {
                if (alpha && (unsigned)gx < LAB_WIDTH && (unsigned)gy < LAB_HEIGHT) {
                    Color *destination = &frame[gy * LAB_WIDTH + gx];
                    *destination = alpha == 15 ? color : blend(*destination, color, alpha);
                }
                if (++gx == left + glyph->width) {
                    gx = left;
                    gy++;
                }
            } while (--count);
        }
        x += glyph->advance;
    }
}

void text(int x, int baseline, enum Font face, const char *label, Color color)
{
    draw_line(x, baseline, face, label, 0, color);
}

const char *text_line(int x, int baseline, int width, enum Font face, const char *label, Color color)
{
    const char *end = label, *space = 0;
    while (*end) {
        const char *last = end;
        width -= fonts[face].glyphs[glyph_index(&last)].advance;
        if (width < 0)
            break;
        if (*end == ' ')
            space = end;
        end = last + 1;
    }
    if (*end && *end != ' ' && space)
        end = space;
    draw_line(x, baseline, face, label, end, color);
    while (*end == ' ')
        end++;
    return end;
}
