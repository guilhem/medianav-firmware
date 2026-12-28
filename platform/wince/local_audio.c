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

/* Not declared by the minimal CE headers. */
IMPORT HANDLE FindFirstFileW(LPCTSTR, FindData *);
IMPORT BOOL FindNextFileW(HANDLE, FindData *);
IMPORT BOOL FindClose(HANDLE);
IMPORT DWORD SetFilePointer(HANDLE, LONG, LONG *, DWORD);
IMPORT DWORD GetFileSize(HANDLE, DWORD *);

/* shortcut: fixed limits, reported as a partial list. Raise them if real sticks reach them. */
enum { FOLDERS = 128, ENTRIES = 8192 };

static Library library;
/* One scan at a time. Only the worker accesses this result until its thread exits. */
static struct {
    Library list;
    int error, seen;
} scan;
static HANDLE scanner, cancel;
/* Folders to read, sorted, so that the limit always leaves out the last ones. */
static uint16_t folders[FOLDERS][LIBRARY_NAME];
static int unread; /* The scan saw no directory entry at all. */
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
    const Track *track = library_track(&library, index);
    memcpy(path + 4, track->name, sizeof track->name);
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

static void queue(const uint16_t *path, int first, int *count)
{
    int at = *count;
    while (at > first && library_compare_folders(path, folders[at - 1]) < 0)
        --at;
    if (*count == FOLDERS) {
        scan.list.partial = 1;
        if (at == FOLDERS)
            return;
    } else {
        ++*count;
    }
    if (at + 1 < *count)
        memmove(folders[at + 1], folders[at], (size_t)(*count - 1 - at) * sizeof *folders);
    memcpy(folders[at], path, sizeof *folders);
}

/* One CE directory lookup can block for seconds on a large stick. */
static DWORD walk(void *stop)
{
    FindData found;
    int count = 1;
    library_clear(&scan.list);
    scan.seen = 0;
    scan.error = LOCAL_OK;
    if (!stick_present()) {
        scan.error = LOCAL_NO_MEDIA;
        return 0;
    }
    folders[0][0] = 0;
    for (int at = 0; at < count; ++at) {
        if (WaitForSingleObject(stop, 0) != WAIT_TIMEOUT)
            return 0;
        wchar_t pattern[4 + LIBRARY_NAME + 2] = L"\\MD\\";
        int base = 0;
        for (; folders[at][base]; ++base)
            pattern[4 + base] = folders[at][base];
        if (base)
            pattern[4 + base++] = '\\';
        pattern[4 + base] = '*';
        HANDLE search = FindFirstFileW(pattern, &found);
        if (search == INVALID_HANDLE_VALUE) {
            DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_NO_MORE_FILES)
                continue;
            goto listing_error;
        }
        do {
            if (scan.seen == ENTRIES || WaitForSingleObject(stop, 0) != WAIT_TIMEOUT) {
                scan.list.partial = 1;
                FindClose(search);
                return 0;
            }
            ++scan.seen;
            int length = 0, separator = 0;
            for (; length < 260 && found.name[length]; ++length)
                separator |= found.name[length] == '\\' || found.name[length] == '/';
            /* Dot names are ".", "..", trash folders and macOS metadata. */
            if (!length || found.name[0] == '.' || separator)
                continue;
            int directory = !!(found.attributes & 0x10);
            if (directory && (found.attributes & 6)) /* Hidden or system. */
                continue;
            /* A folder must leave room for "\\x.mp3". */
            if (base + length >= LIBRARY_NAME - (directory ? 6 : 0)) {
                scan.list.partial = 1;
                continue;
            }
            uint16_t path[LIBRARY_NAME] = {0};
            memcpy(path, pattern + 4, (size_t)base * sizeof *path);
            memcpy(path + base, found.name, (size_t)length * sizeof *path);
            if (directory)
                queue(path, at + 1, &count);
            else
                library_add(&scan.list, path);
        } while (FindNextFileW(search, &found));
        DWORD error = GetLastError();
        if (FindClose(search) && error == ERROR_NO_MORE_FILES)
            continue;
listing_error:
        if (!at || !stick_present()) {
            scan.error = LOCAL_READ_ERROR;
            return 0;
        }
        scan.list.partial = 1;
    }
    return 0;
}

static void clear_tracks(int error)
{
    halt(error);
    library_clear(&library);
    status.track = -1;
    status.duration_ms = status.count = status.partial = 0;
}

void local_audio_scan(void)
{
    if (scanner)
        return;
    clear_tracks(LOCAL_OK);
    unread = 0;
    cancel = CreateEventW(NULL, 1, 0, NULL);
    if (cancel)
        scanner = CreateThread(NULL, 0, walk, cancel, 0, NULL);
    if (!scanner) {
        if (cancel)
            CloseHandle(cancel);
        status.error = LOCAL_READ_ERROR;
        return;
    }
    status.scanning = 1;
}

static void cancel_scan(void)
{
    if (status.scanning) {
        status.scanning = 0; /* Even a result already waiting for collection is now stale. */
        SetEvent(cancel);
    }
}

static void collect_scan(DWORD timeout)
{
    if (!scanner || WaitForSingleObject(scanner, timeout) != 0)
        return;
    CloseHandle(scanner);
    CloseHandle(cancel);
    scanner = cancel = NULL;
    if (!status.scanning)
        return;
    status.scanning = 0;
    scanned_at = GetTickCount();
    unread = !scan.seen;
    if (scan.error) {
        status.error = scan.error;
        return;
    }
    library = scan.list;
    library_shuffle(&library, status.shuffle, scanned_at);
    status.count = library.count;
    status.partial = library.partial;
    status.error = status.count ? LOCAL_OK : LOCAL_NO_TRACKS;
}

void local_audio_shutdown(void)
{
    cancel_scan();
    collect_scan(INFINITE);
    local_audio_stop();
}

const LocalAudioStatus *local_audio_status(void) { return &status; }

const char *local_audio_title(int index)
{
    return index >= 0 && index < library.count ? library_track(&library, index)->title : "";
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
    static int connected, retried;
    if ((!mounted && (connected || status.scanning)) || (library.count && !stick_present())) {
        cancel_scan();
        clear_tracks(LOCAL_NO_MEDIA);
        scanned_at = GetTickCount();
        unread = 1;
        retried = 0;
    }
    collect_scan(0);
    /* CE can publish the mount directory before the stick is readable. A replacement
       stick waits for the cancelled worker to release its only search handle. */
    if (mounted && !scanner && (!connected || (unread && !retried && GetTickCount() - scanned_at >= 2000))) {
        retried = connected; /* Only one delayed retry per mount. */
        local_audio_scan();
        collect_scan(0);
    } else if (status.state == LOCAL_PLAYING) {
        int done, error = directshow_poll(&status.elapsed_ms, &done);
        if (status.duration_ms && status.elapsed_ms > status.duration_ms)
            status.elapsed_ms = status.duration_ms; /* Variable bit rates are estimates. */
        if (error)
            halt(error);
        else if (done)
            finished();
    }
    connected = mounted && (!scanner || status.scanning);
    LocalAudioStatus seen = status;
    seen.elapsed_ms /= 1000;
    if (!memcmp(&seen, &reported, sizeof seen))
        return 0;
    reported = seen;
    return 1;
}
