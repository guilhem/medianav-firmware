/* SPDX-License-Identifier: MIT */
#include "library.h"
#include <string.h>

static unsigned lower(unsigned c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int listed(const uint16_t *name, int length)
{
    if (length < 5 || name[0] == '.' || name[length - 4] != '.')
        return 0;
    for (int i = 0; i < length; ++i)
        if (name[i] == '\\' || name[i] == '/')
            return 0;
    unsigned a = lower(name[length - 3]), b = lower(name[length - 2]), c = lower(name[length - 1]);
    return (a == 'm' && b == 'p' && c == '3') || (a == 'w' && b == 'a' && c == 'v') ||
           (a == 'w' && b == 'm' && c == 'a');
}

static int compare(const uint16_t *a, const uint16_t *b)
{
    while (*a && lower(*a) == lower(*b))
        ++a, ++b;
    return (int)lower(*a) - (int)lower(*b);
}

/* Keeps what the dashboard font can decode: ASCII and two-byte UTF-8. */
static void make_title(char *out, const uint16_t *name, int length)
{
    int used = 0;
    for (int i = 0; i < length; ++i) {
        unsigned c = name[i];
        if (c < 32 || (c >= 127 && c < 160) || c >= 0x800)
            c = '?';
        if (used + (c < 128 ? 1 : 2) >= LIBRARY_TITLE)
            break;
        if (c < 128) {
            out[used++] = (char)c;
        } else {
            out[used++] = (char)(0xc0 | c >> 6);
            out[used++] = (char)(0x80 | (c & 63));
        }
    }
    out[used] = 0;
}

void library_clear(Library *library)
{
    library->count = 0;
    library->current = -1;
}

int library_add(Library *library, const uint16_t *name)
{
    int length = 0;
    while (length < LIBRARY_NAME && name[length])
        ++length;
    if (library->count >= LIBRARY_TRACKS || length >= LIBRARY_NAME || !listed(name, length))
        return 0;
    int at = library->count;
    while (at && compare(name, library->tracks[at - 1].name) < 0)
        --at;
    Track *track = &library->tracks[at];
    memmove(track + 1, track, (size_t)(library->count - at) * sizeof *track);
    memcpy(track->name, name, (size_t)(length + 1) * sizeof *name);
    make_title(track->title, name, length - 4);
    library->order[library->count] = (unsigned char)library->count;
    ++library->count;
    library->current = -1;
    return 1;
}

static void swap(unsigned char *a, unsigned char *b)
{
    unsigned char kept = *a;
    *a = *b;
    *b = kept;
}

void library_shuffle(Library *library, int on, uint32_t seed)
{
    for (int i = 0; i < library->count; ++i)
        library->order[i] = (unsigned char)i;
    if (!on)
        return;
    int first = 0;
    if (library->current >= 0) {
        swap(&library->order[0], &library->order[library->current]);
        first = 1;
    }
    seed |= 1; /* xorshift never leaves zero. */
    for (int i = library->count - 1; i > first; --i) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        swap(&library->order[i], &library->order[first + (int)(seed % (uint32_t)(i - first + 1))]);
    }
}

int library_step(const Library *library, int direction, int wrap)
{
    int count = library->count, at = 0;
    if (!count)
        return -1;
    if (library->current < 0)
        return library->order[direction > 0 ? 0 : count - 1];
    while (at < count - 1 && library->order[at] != library->current)
        ++at;
    at += direction;
    if (at < 0 || at >= count) {
        if (!wrap)
            return -1;
        at = (at + count) % count;
    }
    return library->order[at];
}
