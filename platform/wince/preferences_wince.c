/* SPDX-License-Identifier: MIT */
#include <windows.h>
#include <string.h>
#include "policy.h"
#include "preferences.h"
#include "preferences_wince.h"

#define DIRECTORY L"\\Storage Card2\\MediaNavFirmware"
static const wchar_t *const paths[] = {DIRECTORY L"\\prefs.a", DIRECTORY L"\\prefs.b"};
static Preferences saved, observed;
static int enabled, target, dirty;
static unsigned sequence;
static DWORD changed_at;

/* A corrupt record is replaceable. An unreadable slot might be the latest one. */
static int read_slot(int slot, Preferences *record)
{
    HANDLE f = CreateFileW(paths[slot], GENERIC_READ, 1, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ? 0 : -1;
    }
    DWORD high = 0, size = GetFileSize(f, &high), count = 0;
    int result = size == (DWORD)-1 ? -1 : 0;
    if (!high && size == sizeof *record)
        result = ReadFile(f, record, size, &count, NULL) && count == size ? 1 : -1;
    return CloseHandle(f) ? result : -1;
}

void preferences_load(void)
{
    if (!policy_preferences())
        return;
    int latest = -1;
    Preferences best = {0};
    for (int i = 0; i < 2; ++i) {
        Preferences record;
        int read = read_slot(i, &record);
        if (read < 0) {
            preferences_error(1);
            NKDbgPrintfW(L"LAB preferences read error\n");
            return;
        }
        int n = read ? preferences_sequence(&record) : -1;
        /* Successive slots differ by one, including 65535 -> 0. */
        if (n >= 0 && (latest < 0 || (unsigned short)(n - latest) < 32768)) {
            best = record;
            latest = n;
            target = 1 - i;
        }
    }
    if (latest >= 0)
        preferences_restore(&best);
    sequence = (unsigned short)(latest + 1);
    saved = observed = preferences_capture(sequence);
    enabled = 1;
    NKDbgPrintfW(L"LAB preferences loaded=%d\n", latest);
}

static int store(void)
{
    if (!CreateDirectoryW(DIRECTORY, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return 0;
    HANDLE f = CreateFileW(paths[target], GENERIC_WRITE, 0, NULL, OPEN_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    DWORD count = 0;
    int ok = WriteFile(f, &observed, sizeof observed, &count, NULL) && count == sizeof observed &&
             SetEndOfFile(f) && FlushFileBuffers(f);
    Preferences check;
    return CloseHandle(f) && ok && read_slot(target, &check) == 1 &&
           !memcmp(&check, &observed, sizeof check);
}

int preferences_tick(int closing)
{
    if (!enabled)
        return 0;
    Preferences now = preferences_capture(sequence);
    if (memcmp(&now, &observed, sizeof now)) {
        observed = now;
        changed_at = GetTickCount();
        dirty = memcmp(&now, &saved, sizeof now) != 0;
        if (!dirty)
            return preferences_error(0);
    }
    if (!dirty || (!closing && GetTickCount() - changed_at < 1500))
        return 0;
    dirty = 0; /* Retry a failed save only after a new user change. */
    if (!store()) {
        /* A late failure may still leave a valid newer record. Undo must rewrite it. */
        memset(&saved, 0, sizeof saved);
        NKDbgPrintfW(L"LAB preferences write error\n");
        return preferences_error(1);
    }
    NKDbgPrintfW(L"LAB preferences saved=%u\n", sequence);
    target ^= 1;
    sequence = (unsigned short)(sequence + 1);
    saved = observed = preferences_capture(sequence);
    return preferences_error(0);
}
