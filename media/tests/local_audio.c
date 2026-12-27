/* SPDX-License-Identifier: MIT */
/* Format check, track list and player against a fake stick and a fake filter graph.
   cc -std=c11 -fshort-wchar -Wall -Wextra -Werror -Imedia -Imedia/tests -Iplatform/wince \
      media/format.c media/library.c platform/wince/directshow.c media/tests/local_audio.c \
      -o local-audio-test */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../../platform/wince/local_audio.c"

/* Stick. */

typedef struct {
    const char *name;
    uint8_t bytes[2048];
    uint32_t size;
} File;

static File stick[8];
static int files, present, found_at, open_files, fail_read;
static uint32_t position;
static File *opened;

HANDLE FindFirstFileW(LPCTSTR pattern, FindData *out)
{
    (void)pattern;
    found_at = 0;
    return FindNextFileW(NULL, out) ? (HANDLE)stick : INVALID_HANDLE_VALUE;
}
BOOL FindNextFileW(HANDLE search, FindData *out)
{
    (void)search;
    if (found_at == files)
        return 0;
    memset(out, 0, sizeof *out);
    for (int i = 0; stick[found_at].name[i]; ++i)
        out->name[i] = (unsigned char)stick[found_at].name[i];
    ++found_at;
    return 1;
}
BOOL FindClose(HANDLE search) { (void)search; return 1; }
HANDLE CreateFileW(LPCTSTR path, DWORD a, DWORD b, void *c, DWORD d, DWORD e, HANDLE g)
{
    (void)a, (void)b, (void)c, (void)d, (void)e, (void)g;
    assert(path[0] == '\\' && path[1] == 'M' && path[2] == 'D' && path[3] == '\\');
    for (int f = 0; present && f < files; ++f) {
        int i = 0;
        while (stick[f].name[i] && path[4 + i] == (unsigned char)stick[f].name[i])
            ++i;
        if (!stick[f].name[i] && !path[4 + i]) {
            opened = &stick[f];
            position = 0;
            ++open_files;
            return opened;
        }
    }
    return INVALID_HANDLE_VALUE;
}
DWORD GetFileSize(HANDLE h, DWORD *high) { (void)h, (void)high; return opened->size; }
DWORD SetFilePointer(HANDLE h, LONG to, LONG *high, DWORD from)
{
    (void)h, (void)high, (void)from;
    return position = (uint32_t)to;
}
BOOL ReadFile(HANDLE h, LPVOID out, DWORD size, DWORD *count, LPVOID overlapped)
{
    (void)h, (void)overlapped;
    if (!present || fail_read)
        return 0;
    *count = position >= opened->size ? 0 : opened->size - position < size ? opened->size - position : size;
    memcpy(out, opened->bytes + position, *count);
    position += *count;
    return 1;
}
BOOL CloseHandle(HANDLE h) { (void)h; --open_files; return 1; }
DWORD GetFileAttributesW(LPCTSTR path) { (void)path; return present ? 0x10 : 0xffffffffu; }
static DWORD ticks = 12345;
DWORD GetTickCount(void) { return ticks; }

/* Filter graph. One object per interface; live counts unreleased references. */

typedef struct { void **methods; } Object;
static int live, running, paused, queries, failing_query = -1, completion;
static int32_t create_result, render_result, run_result;
static int64_t media_length, media_position;

static uint32_t fake_release(void *self) { (void)self; assert(live > 0); return (uint32_t)--live; }
static int32_t fake_run(void *self) { (void)self; running = 1; paused = 0; return run_result; }
static int32_t fake_pause(void *self) { (void)self; paused = 1; return 1; /* S_FALSE */ }
static int32_t fake_stop(void *self) { (void)self; running = paused = 0; return 0; }
static int32_t fake_wait(void *self, int32_t timeout, int32_t *code)
{
    (void)self;
    assert(running && !paused && !timeout);
    *code = completion;
    return completion ? 0 : (int32_t)0x80004004;
}
static int32_t fake_duration(void *self, int64_t *out) { (void)self; *out = media_length; return 0; }
static int32_t fake_position(void *self, int64_t *out) { (void)self; *out = media_position; return 0; }

static void *control_methods[16] = {[2] = (void *)fake_release, [7] = (void *)fake_run,
                                    [8] = (void *)fake_pause, [9] = (void *)fake_stop};
static void *event_methods[16] = {[2] = (void *)fake_release, [9] = (void *)fake_wait};
static void *seeking_methods[16] = {[2] = (void *)fake_release, [10] = (void *)fake_duration,
                                    [12] = (void *)fake_position};
static Object control_object = {control_methods}, event_object = {event_methods},
              seeking_object = {seeking_methods};

static int32_t fake_query(void *self, const void *iid, void **out)
{
    (void)self;
    if (queries++ == failing_query)
        return (int32_t)0x80004002;
    uint32_t first = *(const uint32_t *)iid;
    *out = first == 0x56a868b1 ? &control_object : first == 0x56a868b6 ? &event_object : &seeking_object;
    ++live;
    return 0;
}
static int32_t fake_render(void *self, const wchar_t *path, const wchar_t *playlist)
{
    (void)self, (void)path, (void)playlist;
    completion = 0;
    media_position = 0;
    return render_result;
}
static void *graph_methods[16] = {[0] = (void *)fake_query, [2] = (void *)fake_release,
                                  [13] = (void *)fake_render};
static Object graph_object = {graph_methods};

int32_t CoInitializeEx(void *reserved, DWORD model) { (void)reserved, (void)model; return 0; }
int32_t CoCreateInstance(const void *class, void *outer, DWORD context, const void *iid, void **out)
{
    (void)class, (void)outer, (void)context, (void)iid;
    if (create_result < 0)
        return create_result;
    assert(!live);
    queries = 0;
    *out = &graph_object;
    ++live;
    return 0;
}

/* Synthetic files. */

static const uint8_t asf_bytes_header[16] = {0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
                                             0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c};
static const uint8_t asf_bytes_stream[16] = {0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11,
                                             0x8e, 0xe6, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65};
static const uint8_t asf_bytes_audio[16] = {0x40, 0x9e, 0x69, 0xf8, 0x4d, 0x5b, 0xcf, 0x11,
                                            0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};
static const uint8_t asf_bytes_video[16] = {0xc0, 0xef, 0x19, 0xbc, 0x4d, 0x5b, 0xcf, 0x11,
                                            0xa8, 0xfd, 0x00, 0x80, 0x5f, 0x5c, 0x44, 0x2b};

static void put32(uint8_t *out, uint32_t value)
{
    for (int i = 0; i < 4; ++i)
        out[i] = (uint8_t)(value >> (8 * i));
}
static File *add(const char *name, uint32_t size)
{
    File *f = &stick[files++];
    *f = (File){.name = name, .size = size};
    return f;
}
static void make_wav(File *f)
{
    memcpy(f->bytes, "RIFF\0\0\0\0WAVEfmt \20\0\0\0\1\0\1\0", 24);
    put32(f->bytes + 4, f->size - 8);
    put32(f->bytes + 24, 8000);
    put32(f->bytes + 28, 8000);
    memcpy(f->bytes + 32, "\1\0\10\0data", 8);
    put32(f->bytes + 40, f->size - 44);
}
/* MPEG-1 layer III, 128 kbit/s, 44100 Hz: 417-byte frames. */
static void make_mp3(File *f, uint32_t at)
{
    for (; at + 4 <= f->size; at += 417)
        memcpy(f->bytes + at, "\xff\xfb\x90\x00", 4);
}
static void make_wma(File *f)
{
    uint8_t *b = f->bytes;
    memcpy(b, asf_bytes_header, 16);
    put32(b + 16, 30 + 106);
    memcpy(b + 30, asf_bytes_stream, 16);
    put32(b + 46, 106);
    memcpy(b + 54, asf_bytes_audio, 16);
    put32(b + 30 + 64, 28);
    b[30 + 78] = 0x61, b[30 + 79] = 1, b[30 + 80] = 2;
    put32(b + 30 + 82, 44100);
    put32(b + 30 + 86, 16000);
    put32(b + 30 + 90, 1487); /* Block alignment, then no bit depth. */
    b[30 + 94] = 10;
}

static int read_memory(void *context, uint32_t offset, void *out, uint32_t size)
{
    const File *f = context;
    assert(offset <= f->size && size <= f->size - offset);
    memcpy(out, f->bytes + offset, size);
    return 1;
}
static int read_fails(void *context, uint32_t offset, void *out, uint32_t size)
{
    (void)context, (void)offset, (void)out, (void)size;
    return 0;
}
static enum FormatResult checked(File *f) { return format_check(read_memory, f, f->size); }

static void formats(void)
{
    File f = {.size = 1000};
    make_wav(&f);
    assert(checked(&f) == FORMAT_OK);
    assert(format_check(read_fails, &f, f.size) == FORMAT_IO_ERROR);
    f.bytes[20] = 3; /* Floating point. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    static const uint8_t extensible_pcm[24] = {22, 0, 16, 0, 3, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0x10, 0,
                                               0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
    f.bytes[16] = 40, f.bytes[20] = 0xfe, f.bytes[21] = 0xff, f.bytes[34] = 16;
    f.bytes[32] = 2;
    memcpy(f.bytes + 36, extensible_pcm, sizeof extensible_pcm);
    memcpy(f.bytes + 60, "data", 4);
    put32(f.bytes + 64, f.size - 68);
    assert(checked(&f) == FORMAT_OK);
    f.bytes[44] = 3; /* Extensible floating point. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);

    f = (File){.size = 1000};
    make_wav(&f);
    put32(f.bytes + 4, f.size - 7); /* RIFF one byte past the file. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wav(&f);
    put32(f.bytes + 40, f.size - 43); /* Data one byte past the file. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    put32(f.bytes + 40, 0); /* Empty data. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    put32(f.bytes + 40, 955); /* An odd length is whole 8-bit mono blocks. */
    assert(checked(&f) == FORMAT_OK);
    f.bytes[32] = 2, f.bytes[34] = 16; /* But not whole 16-bit ones. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    put32(f.bytes + 40, 954);
    assert(checked(&f) == FORMAT_OK);
    f.bytes[32] = 4; /* Block alignment that contradicts the format. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    f.bytes[32] = 0;
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wav(&f);
    put32(f.bytes + 28, 0); /* No byte rate. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);

    f = (File){.size = 1000};
    make_wav(&f);
    f.bytes[16] = 50, f.bytes[20] = 2, f.bytes[34] = 4; /* ADPCM, 256-byte blocks. */
    f.bytes[32] = 0, f.bytes[33] = 1;
    memcpy(f.bytes + 36, "\40\0\364\1\7\0\0\0", 8); /* 32 bytes: 500 samples, 7 pairs. */
    memcpy(f.bytes + 70, "data", 4);
    put32(f.bytes + 74, 768);
    assert(checked(&f) == FORMAT_OK);
    put32(f.bytes + 74, 769);
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    put32(f.bytes + 74, 768);
    static const uint8_t bad_adpcm[][2] = {{36, 31}, {36, 33}, {38, 0}, {40, 0}, {40, 6}, {40, 8}};
    for (unsigned i = 0; i < sizeof bad_adpcm / sizeof *bad_adpcm; ++i) {
        File bad = f;
        bad.bytes[bad_adpcm[i][0]] = bad_adpcm[i][1];
        if (bad_adpcm[i][0] == 38)
            bad.bytes[39] = 0; /* No samples per block. */
        assert(checked(&bad) == FORMAT_UNSUPPORTED);
    }
    f.bytes[16] = 16; /* No extension. */
    memcpy(f.bytes + 36, "data", 4);
    put32(f.bytes + 40, 768);
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    f = (File){.size = 1000};
    make_wav(&f);
    memcpy(f.bytes + 36, "LIST\3\0\0\0abc\0data", 16); /* Odd chunk and its padding. */
    put32(f.bytes + 52, f.size - 56);
    assert(checked(&f) == FORMAT_OK);
    memcpy(f.bytes + 48, "JUNK", 4); /* No data chunk. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wav(&f);
    memcpy(f.bytes + 12, "data\4\0\0\0", 8); /* Data before fmt. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wav(&f);
    put32(f.bytes + 16, 0xfffffff0u); /* fmt chunk longer than the file. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    memcpy(f.bytes + 12, "JUNK", 4);
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    memcpy(f.bytes + 8, "AVI ", 4);
    assert(checked(&f) == FORMAT_UNSUPPORTED);

    f = (File){.size = 1000};
    make_mp3(&f, 0);
    assert(checked(&f) == FORMAT_OK);
    f.size = 300; /* Cut inside the first frame. */
    assert(checked(&f) == FORMAT_OK);
    f.size = 1000;
    f.bytes[417] = 0; /* No second frame. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    memcpy(f.bytes + 417, "TAG", 3);
    assert(checked(&f) == FORMAT_OK);
    memcpy(f.bytes, "\xff\xf1\x50\x80", 4); /* ADTS AAC. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);

    f = (File){.size = 1000};
    memcpy(f.bytes, "ID3\3\0\0\0\0\1\0", 10); /* 128 bytes of tag, then padding. */
    make_mp3(&f, 150);
    assert(checked(&f) == FORMAT_OK);
    f.bytes[6] = 0x7f;
    assert(checked(&f) == FORMAT_UNSUPPORTED);

    f = (File){.size = 1000};
    make_wma(&f);
    assert(checked(&f) == FORMAT_OK);
    f.bytes[30 + 78] = 0x62; /* WMA Pro. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    f.bytes[30 + 78] = 0x61;
    static const uint32_t bad_rates[] = {0, 7999, 48001, 0xffffffffu};
    for (unsigned i = 0; i < sizeof bad_rates / sizeof *bad_rates; ++i) {
        put32(f.bytes + 30 + 82, bad_rates[i]);
        assert(checked(&f) == FORMAT_UNSUPPORTED);
    }
    make_wma(&f);
    put32(f.bytes + 30 + 90, 0); /* No block alignment. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wma(&f);
    put32(f.bytes + 46, 95); /* Too short for a WAVEFORMATEX. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wma(&f);
    put32(f.bytes + 30 + 86, 0); /* No byte rate. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wma(&f);
    /* Below a WAVEFORMATEX, below its extension, past the object. */
    static const uint32_t bad_lengths[] = {0, 17, 27, 29, 0xffffffffu};
    for (unsigned i = 0; i < sizeof bad_lengths / sizeof *bad_lengths; ++i) {
        put32(f.bytes + 30 + 64, bad_lengths[i]);
        assert(checked(&f) == FORMAT_UNSUPPORTED);
    }
    make_wma(&f);
    memcpy(f.bytes + 54, asf_bytes_video, 16);
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wma(&f);
    put32(f.bytes + 16, 800); /* A video type hidden further in the header, across two reads. */
    memcpy(f.bytes + 30 + 505, asf_bytes_video, 16);
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    make_wma(&f);
    put32(f.bytes + 46, 0); /* An object that does not advance. */
    assert(checked(&f) == FORMAT_UNSUPPORTED);

    f = (File){.size = 1000};
    assert(checked(&f) == FORMAT_UNSUPPORTED);
    f.size = 0;
    assert(checked(&f) == FORMAT_UNSUPPORTED);
}

static void names(void)
{
    static Library list;
    library_clear(&list);
    assert(library_add(&list, (const uint16_t *)L"\u00e9t\u00e9 \u4e00.Mp3"));
    assert(!strcmp(list.tracks[0].title, "\xc3\xa9t\xc3\xa9 ?"));
    assert(library_add(&list, (const uint16_t *)L"a.WMA") && library_add(&list, (const uint16_t *)L"b.wav"));
    static const wchar_t *const refused[] = {L"._a.mp3", L"wav", L".mp3", L"a.m4a", L"a.aac", L"a.avi",
                                             L"d\\a.mp3", L"d/a.mp3"};
    for (unsigned i = 0; i < sizeof refused / sizeof *refused; ++i)
        assert(!library_add(&list, (const uint16_t *)refused[i]));

    uint16_t longest[64] = {0};
    for (int i = 0; i < 50; ++i)
        longest[i] = 0xe9;
    memcpy(longest + 50, L".wav", 10);
    library_clear(&list);
    assert(library_add(&list, longest) && strlen(list.tracks[0].title) == 46);

    library_clear(&list);
    for (int i = 0; i < LIBRARY_TRACKS + 1; ++i) {
        uint16_t n[] = {(uint16_t)('a' + i / 26), (uint16_t)('a' + i % 26), '.', 'm', 'p', '3', 0};
        assert(library_add(&list, n) == (i < LIBRARY_TRACKS));
    }
    list.current = 7;
    library_shuffle(&list, 1, 99);
    int seen[LIBRARY_TRACKS] = {0};
    for (int i = 0; i < list.count; ++i)
        assert(!seen[list.order[i]]++);
    assert(list.order[0] == 7);
}

static void complete(void)
{
    completion = 1;
    local_audio_tick(1);
}

static void stopped_with(int error)
{
    assert(status.state == LOCAL_STOPPED && status.error == error && !live && !open_files);
}

static void player(void)
{
    assert(local_audio_scan() == 0 && status.error == LOCAL_NO_MEDIA);
    local_audio_toggle();
    local_audio_skip(1);
    local_audio_play(0);
    assert(status.state == LOCAL_STOPPED);
    present = 1;
    assert(local_audio_tick(1) && status.error == LOCAL_NO_TRACKS);
    make_mp3(add("b.mp3", 1000), 0);
    make_wav(add("a.wav", 1000));
    make_wma(add("c.wma", 1000));
    add("video.avi", 100);
    ticks += 1999;
    assert(!local_audio_tick(1));
    ++ticks;
    assert(local_audio_tick(1) && status.count == 3 && !strcmp(local_audio_title(0), "a") && !*local_audio_title(3));

    /* Play, position, pause, resume, natural advance to the end. */
    media_length = 2500 * 10000;
    local_audio_play(0);
    assert(status.state == LOCAL_PLAYING && status.duration_ms == 2500 && live == 4 && !open_files);
    assert(local_audio_tick(1) && !local_audio_tick(1));
    media_position = 1200 * 10000;
    assert(local_audio_tick(1) && status.elapsed_ms == 1200);
    local_audio_toggle();
    completion = 1; /* Not asked for while paused. */
    local_audio_tick(1);
    assert(status.state == LOCAL_PAUSED && paused && status.elapsed_ms == 1200);
    completion = 0;
    local_audio_play(-1);
    assert(status.state == LOCAL_PLAYING && !paused);
    media_position = 9000 * 10000;
    local_audio_tick(1);
    assert(status.elapsed_ms == 2500);
    complete();
    assert(status.track == 1 && status.state == LOCAL_PLAYING && live == 4);
    complete();
    complete();
    stopped_with(LOCAL_OK);
    assert(status.track == 0 && !status.duration_ms);

    /* Two hours convert without a 64-bit division. */
    media_length = 7200 * 10000000LL;
    local_audio_play(0);
    assert(status.duration_ms >= 7200000 && status.duration_ms < 7200010);

    /* Repeat one, repeat all, manual wrap. */
    local_audio_set_repeat(LOCAL_REPEAT_ONE);
    local_audio_play(2);
    complete();
    assert(status.track == 2 && status.state == LOCAL_PLAYING);
    local_audio_set_repeat(LOCAL_REPEAT_ALL);
    complete();
    assert(status.track == 0 && status.state == LOCAL_PLAYING);
    local_audio_skip(-1);
    assert(status.track == 2);
    local_audio_skip(1);
    assert(status.track == 0);
    local_audio_stop();
    stopped_with(LOCAL_OK);

    /* An unsupported file is passed over by next and reported when chosen. */
    stick[0].bytes[0] = 0; /* b.mp3 */
    local_audio_play(0);
    local_audio_skip(1);
    assert(status.track == 2 && status.state == LOCAL_PLAYING);
    local_audio_play(1);
    stopped_with(LOCAL_BAD_FILE);
    make_mp3(&stick[0], 0);

    /* Every failure releases the graph. */
    fail_read = 1;
    local_audio_play(0);
    stopped_with(LOCAL_READ_ERROR);
    fail_read = 0;
    create_result = (int32_t)0x80040154;
    local_audio_play(0);
    stopped_with(LOCAL_OUTPUT_ERROR);
    create_result = 0;
    render_result = (int32_t)0x80040111;
    local_audio_play(0);
    stopped_with(LOCAL_BAD_FILE);
    render_result = 0x00040258; /* Audio not rendered. */
    local_audio_play(0);
    stopped_with(LOCAL_OUTPUT_ERROR);
    render_result = 0;
    for (failing_query = 0; failing_query < 3; ++failing_query) {
        local_audio_play(0);
        stopped_with(LOCAL_OUTPUT_ERROR);
    }
    failing_query = -1;
    run_result = (int32_t)0x80004005;
    local_audio_play(0);
    stopped_with(LOCAL_OUTPUT_ERROR);
    run_result = 0;
    local_audio_play(0);
    completion = 3; /* EC_ERRORABORT */
    local_audio_tick(1);
    stopped_with(LOCAL_READ_ERROR);

    /* Pulling the stick while paused releases everything and empties the list. */
    local_audio_play(0);
    local_audio_toggle();
    present = 0;
    assert(local_audio_tick(1) && status.count == 0 && status.track == -1 && !*local_audio_title(0));
    stopped_with(LOCAL_NO_MEDIA);
    present = 1;
    ticks += 2000;
    assert(local_audio_tick(1) && status.count == 3);
    assert(local_audio_tick(0) && !status.count);
    assert(local_audio_tick(1) && status.count == 3);
}

int main(void)
{
    formats();
    names();
    player();
    puts("local audio: ok");
    return 0;
}
