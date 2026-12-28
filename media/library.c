/* SPDX-License-Identifier: MIT */
#include "library.h"
#include <string.h>

static unsigned lower(unsigned c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* A backslash sorts before any character, which keeps subfolders next to their parent. */
static unsigned rank(unsigned c) { return c == '\\' ? 1 : lower(c); }

static int length_of(const uint16_t *path)
{
    int length = 0;
    while (length < LIBRARY_NAME && path[length])
        ++length;
    return length;
}

/* Offset of the last backslash, 0 at the root. */
static int folder_length(const uint16_t *path)
{
    int at = 0;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\')
            at = i;
    return at;
}

static int compare_range(const uint16_t *a, int na, const uint16_t *b, int nb)
{
    for (int i = 0; i < na && i < nb; ++i) {
        int difference = (int)rank(a[i]) - (int)rank(b[i]);
        if (difference)
            return difference;
    }
    return na - nb;
}

int library_compare_folders(const uint16_t *a, const uint16_t *b)
{
    return compare_range(a, length_of(a), b, length_of(b));
}

/* By folder, then by file name, so that a folder's tracks stay together. */
static int compare(const uint16_t *a, const uint16_t *b)
{
    int fa = folder_length(a), fb = folder_length(b);
    int difference = compare_range(a, fa, b, fb);
    return difference ? difference :
           compare_range(a + fa, length_of(a) - fa, b + fb, length_of(b) - fb);
}

static int listed(const uint16_t *path, int length)
{
    int file = 0; /* Start of the current part, finally of the file name. */
    for (int i = 0; i < length; ++i) {
        if (path[i] == '/' || (i == file && (path[i] == '.' || path[i] == '\\')))
            return 0;
        if (path[i] == '\\')
            file = i + 1;
    }
    if (length - file < 5 || path[length - 4] != '.')
        return 0;
    unsigned a = lower(path[length - 3]), b = lower(path[length - 2]), c = lower(path[length - 1]);
    return (a == 'm' && b == 'p' && c == '3') || (a == 'w' && b == 'a' && c == 'v') ||
           (a == 'w' && b == 'm' && c == 'a');
}

/* Keeps what the dashboard font can decode: ASCII and two-byte UTF-8. */
static int append(char *out, int used, const uint16_t *name, int length)
{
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
    return used;
}

/* The file name comes first: a long folder name is what gets cut. */
static void make_title(char *out, const uint16_t *path, int length)
{
    int folder = folder_length(path), file = folder ? folder + 1 : 0, parent = folder;
    int used = append(out, 0, path + file, length - 4 - file);
    if (!folder)
        return;
    while (parent && path[parent - 1] != '\\')
        --parent;
    static const uint16_t open[] = {' ', '('}, close[] = {')'};
    used = append(out, used, open, 2);
    used = append(out, used, path + parent, folder - parent);
    append(out, used, close, 1);
}

void library_clear(Library *library)
{
    library->count = 0;
    library->current = -1;
    library->partial = 0;
}

const Track *library_track(const Library *library, int index)
{
    return &library->tracks[library->sorted[index]];
}

int library_add(Library *library, const uint16_t *path)
{
    int length = length_of(path);
    if (length >= LIBRARY_NAME || !listed(path, length))
        return 0;
    /* A large directory can arrive in reverse order. Move indices, not UTF-16 paths. */
    int at = 0, slot = library->count, end = slot;
    while (at < end) {
        int mid = (at + end) / 2;
        if (compare(path, library_track(library, mid)->name) < 0)
            end = mid;
        else
            at = mid + 1;
    }
    if (library->count == LIBRARY_TRACKS) {
        library->partial = 1;
        if (at == LIBRARY_TRACKS)
            return 0;
        slot = library->sorted[--library->count];
    }
    memmove(library->sorted + at + 1, library->sorted + at, (size_t)(library->count - at));
    library->sorted[at] = (unsigned char)slot;
    Track *track = &library->tracks[slot];
    memcpy(track->name, path, (size_t)(length + 1) * sizeof *path);
    make_title(track->title, path, length);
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
