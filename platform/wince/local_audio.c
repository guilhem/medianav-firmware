/* SPDX-License-Identifier: MIT */
#include "local_audio.h"
#include "directshow.h"
#include "format.h"
#include "library.h"
#include <string.h>
#include <windows.h>

/* The CE form has an object identifier and no short name. */
typedef struct {
    DWORD attributes, times[6], size_high, size_low, oid;
    WCHAR name[260];
} FindData;
_Static_assert(sizeof(FindData) == 560, "CE find data layout");

/* Not declared by the lab windows.h. */
IMPORT HANDLE FindFirstFileW(LPCTSTR, FindData *);
IMPORT BOOL FindNextFileW(HANDLE, FindData *);
IMPORT BOOL FindClose(HANDLE);
IMPORT DWORD SetFilePointer(HANDLE, LONG, LONG *, DWORD);
IMPORT DWORD GetFileSize(HANDLE, DWORD *);

static Library library;
static DWORD scanned_at;
static LocalAudioStatus status = {.track = -1}, reported = {.track = -1};

static int stick_present(void)
{
    DWORD attributes = GetFileAttributesW(L"\\MD");
    return attributes != 0xffffffffUL && (attributes & 0x10); /* FILE_ATTRIBUTE_DIRECTORY */
}

static void halt(int error)
{
    directshow_close();
    status.state = LOCAL_STOPPED;
    status.elapsed_ms = 0;
    status.error = error;
}

static int read_at(void *context, uint32_t offset, void *out, uint32_t size)
{
    DWORD count = 0;
    return SetFilePointer(context, (LONG)offset, NULL, 0) == offset &&
           ReadFile(context, out, size, &count, NULL) && count == size;
}

static int check(const wchar_t *path)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, 1 /* FILE_SHARE_READ */, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE)
        return stick_present() ? LOCAL_READ_ERROR : LOCAL_NO_MEDIA;
    DWORD size = GetFileSize(file, NULL);
    int error = LOCAL_READ_ERROR;
    if (size != 0xffffffffUL) {
        /* SetFilePointer offsets are signed here. */
        enum FormatResult result = size > 0x7fffffffUL ? FORMAT_UNSUPPORTED :
                                   format_check(read_at, file, size);
        error = result == FORMAT_OK ? LOCAL_OK :
                result == FORMAT_IO_ERROR ? LOCAL_READ_ERROR : LOCAL_BAD_FILE;
    }
    CloseHandle(file);
    return error;
}

static int start(int index)
{
    wchar_t path[4 + LIBRARY_NAME] = L"\\MD\\";

    directshow_close();
    library.current = status.track = index;
    status.elapsed_ms = status.duration_ms = 0;
    memcpy(path + 4, library.tracks[index].name, sizeof library.tracks[index].name);
    int error = check(path);
    if (!error)
        error = directshow_open(path, &status.duration_ms);
    if (!error)
        error = directshow_run();
    return error;
}

/* A nonzero step passes over unsupported files in that direction. */
static void begin(int index, int step, int wrap)
{
    int error = LOCAL_BAD_FILE;
    for (int tries = 0; index >= 0 && tries < library.count; ++tries) {
        error = start(index);
        if (error != LOCAL_BAD_FILE || !step)
            break;
        index = library_step(&library, step, wrap);
    }
    if (error) {
        halt(error);
    } else {
        status.state = LOCAL_PLAYING;
        status.error = LOCAL_OK;
    }
}

int local_audio_scan(void)
{
    FindData found;
    scanned_at = GetTickCount();

    halt(LOCAL_OK);
    library_clear(&library);
    if (stick_present()) {
        HANDLE search = FindFirstFileW(L"\\MD\\*", &found);
        if (search != INVALID_HANDLE_VALUE) {
            do {
                if (!(found.attributes & 0x10))
                    library_add(&library, (const uint16_t *)found.name);
            } while (FindNextFileW(search, &found));
            FindClose(search);
        }
        if (!library.count)
            status.error = LOCAL_NO_TRACKS;
    } else {
        status.error = LOCAL_NO_MEDIA;
    }
    library_shuffle(&library, status.shuffle, GetTickCount());
    status.track = -1;
    status.duration_ms = 0;
    status.count = library.count;
    return library.count;
}

const LocalAudioStatus *local_audio_status(void) { return &status; }

const char *local_audio_title(int index)
{
    return index >= 0 && index < library.count ? library.tracks[index].title : "";
}

void local_audio_play(int index)
{
    if (index == -1) {
        if (status.state != LOCAL_PLAYING)
            local_audio_toggle();
    } else if (index >= 0 && index < library.count) {
        begin(index, 0, 0);
    }
}

void local_audio_toggle(void)
{
    if (status.state == LOCAL_PLAYING) {
        if (directshow_pause())
            halt(LOCAL_OUTPUT_ERROR);
        else
            status.state = LOCAL_PAUSED;
    } else if (status.state == LOCAL_PAUSED) {
        if (directshow_run())
            halt(LOCAL_OUTPUT_ERROR);
        else
            status.state = LOCAL_PLAYING;
    } else if (library.count) {
        begin(library.current < 0 ? library.order[0] : library.current, 1, 1);
    }
}

void local_audio_stop(void) { halt(LOCAL_OK); }

void local_audio_skip(int direction)
{
    int step = direction < 0 ? -1 : 1;
    if (library.count)
        begin(library_step(&library, step, 1), step, 1);
}

void local_audio_set_repeat(int repeat)
{
    if (repeat >= LOCAL_REPEAT_OFF && repeat <= LOCAL_REPEAT_ONE)
        status.repeat = repeat;
}

void local_audio_set_shuffle(int on)
{
    status.shuffle = !!on;
    library_shuffle(&library, status.shuffle, GetTickCount());
}

static void finished(void)
{
    int all = status.repeat == LOCAL_REPEAT_ALL;
    int next = status.repeat == LOCAL_REPEAT_ONE ? library.current : library_step(&library, 1, all);
    if (next >= 0) {
        begin(next, status.repeat == LOCAL_REPEAT_ONE ? 0 : 1, all);
    } else {
        halt(LOCAL_OK);
        library.current = status.track = library.order[0];
        status.duration_ms = 0;
    }
}

int local_audio_tick(int mounted)
{
    static int connected;
    /* CE can publish the mount directory before the stick is readable. */
    if (mounted && (!connected || (!library.count && GetTickCount() - scanned_at >= 2000))) {
        local_audio_scan();
    } else if ((!mounted && connected) || (library.count && !stick_present())) {
        halt(LOCAL_NO_MEDIA);
        library_clear(&library);
        status.track = -1;
        status.count = 0;
        status.duration_ms = 0;
    } else if (status.state == LOCAL_PLAYING) {
        int done, error = directshow_poll(&status.elapsed_ms, &done);
        if (status.duration_ms && status.elapsed_ms > status.duration_ms)
            status.elapsed_ms = status.duration_ms; /* Variable bit rates are estimates. */
        if (error)
            halt(error);
        else if (done)
            finished();
    }
    connected = mounted;
    LocalAudioStatus seen = status;
    seen.elapsed_ms /= 1000;
    if (!memcmp(&seen, &reported, sizeof seen))
        return 0;
    reported = seen;
    return 1;
}
