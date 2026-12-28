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

static Color blend(Color background, Color color, unsigned alpha)
{
    unsigned beta = 15 - alpha;
    unsigned red = ((color >> 11) * alpha + (background >> 11) * beta + 7) / 15;
    unsigned green = (((color >> 5) & 63) * alpha + ((background >> 5) & 63) * beta + 7) / 15;
    unsigned blue = ((color & 31) * alpha + (background & 31) * beta + 7) / 15;
    return (Color)(red << 11 | green << 5 | blue);
}

static void pixel(int x, int y, Color color, int alpha)
{
    if (alpha <= 0 || (unsigned)x >= LAB_WIDTH || (unsigned)y >= LAB_HEIGHT)
        return;
    Color *dst = frame + y * LAB_WIDTH + x;
    *dst = alpha >= 15 ? color : blend(*dst, color, alpha);
}

/* Approximate one pixel of edge coverage using squared distances, without a float runtime. */
static int coverage(int distance2, int radius)
{
    return (radius * radius + radius - distance2) * 15 / (2 * radius);
}

void round_fill(LabRect r, int radius, Color color)
{
    if (radius > r.width / 2)
        radius = r.width / 2;
    if (radius > r.height / 2)
        radius = r.height / 2;
    if (radius <= 0) {
        fill(r, color);
        return;
    }
    fill((LabRect){r.x, r.y + radius, r.width, r.height - 2 * radius}, color);
    int inset = 0;
    for (int row = radius - 1; row >= 0; --row) {
        int dy = 2 * (radius - row) - 1, top = r.y + row, bottom = r.y + r.height - 1 - row;
        while (inset < radius) {
            int dx = 2 * (radius - inset) - 1;
            if (dx * dx + dy * dy < (2 * radius + 1) * (2 * radius + 1))
                break;
            ++inset;
        }
        int i = inset;
        for (; i < radius; ++i) {
            int dx = 2 * (radius - i) - 1;
            int alpha = coverage((dx * dx + dy * dy) / 4, radius);
            if (alpha >= 15)
                break;
            pixel(r.x + i, top, color, alpha);
            pixel(r.x + i, bottom, color, alpha);
            pixel(r.x + r.width - 1 - i, top, color, alpha);
            pixel(r.x + r.width - 1 - i, bottom, color, alpha);
        }
        fill((LabRect){r.x + i, top, r.width - 2 * i, 1}, color);
        fill((LabRect){r.x + i, bottom, r.width - 2 * i, 1}, color);
    }
}

void disk(int x, int y, int radius, Color color)
{
    round_fill((LabRect){x - radius, y - radius, 2 * radius + 1, 2 * radius + 1}, radius, color);
}

void ring(int cx, int cy, int radius, int stroke, Color color)
{
    int inner = radius - stroke;
    if (inner <= 0) {
        disk(cx, cy, radius, color);
        return;
    }
    for (int y = -radius; y <= radius; y++) {
        for (int x = -radius; x <= radius; x++) {
            int d = x * x + y * y;
            if (d >= inner * (inner - 1) && d <= radius * (radius + 1)) {
                int alpha = d < inner * (inner + 1) ? 15 - coverage(d, inner) :
                            d > radius * (radius - 1) ? coverage(d, radius) : 15;
                pixel(cx + x, cy + y, color, alpha);
            }
        }
    }
}

void line(int x, int y, int to_x, int to_y, int stroke, Color color)
{
    int sx = to_x > x ? 1 : -1, sy = to_y > y ? 1 : -1;
    int dx = (to_x - x) * sx, dy = (to_y - y) * sy;
    if (!dx || !dy) {
        fill((LabRect){(sx > 0 ? x : to_x) - stroke / 2, (sy > 0 ? y : to_y) - stroke / 2,
                       dx + stroke, dy + stroke}, color);
        return;
    }
    int steep = dy > dx, length = steep ? dy : dx;
    int step = (256 * (steep ? dx : dy) + length / 2) / length;
    int start = (steep ? x : y) * 256 - (stroke / 2) * 256;
    /* Widen diagonal strokes by up to 41% in the minor axis. */
    int span = stroke * (256 + step * step / 620);
    start -= (span - stroke * 256) / 2;
    for (int i = 0; i <= length; ++i) {
        int pos = start + i * step * (steep ? sx : sy);
        int along = steep ? y + i * sy : x + i * sx;
        for (int across = pos >> 8; across * 256 < pos + span; ++across) {
            int left = across * 256, right = left + 256;
            if (left < pos)
                left = pos;
            if (right > pos + span)
                right = pos + span;
            pixel(steep ? across : along, steep ? along : across, color, (right - left) * 15 / 256);
        }
    }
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

void fit_text(int x, int baseline, int width, enum Font face, const char *label, Color ink)
{
    if (text_width(face, label) <= width) {
        text(x, baseline, face, label, ink);
        return;
    }
    const char *end = label;
    int used = 0;
    width -= text_width(face, "...");
    while (*end) {
        const char *last = end;
        int advance = fonts[face].glyphs[glyph_index(&last)].advance;
        if (used + advance > width)
            break;
        used += advance;
        end = last + 1;
    }
    draw_line(x, baseline, face, label, end, ink);
    if (width >= 0)
        text(x + used, baseline, face, "...", ink);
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
