/* SPDX-License-Identifier: MIT */
#pragma once
#include "session.h"
#include <string.h>

/* A handle pins this generation until every participant exits. A new launcher
   refuses an existing mapping, including one still held by a stop client. */
#define CONTROL_NAME L"MediaNavPreview.913.3"
#define GUARD_NAME L"MediaNavPreviewGuard"

enum { START_MS = 8000, PROMPT_MS = 15000, PAINT_MS = 3000, LIMIT_MS = 30000 };
typedef struct {
    BYTE build[32];
    DWORD started, approved, child;
    volatile LONG phase, paint, fallback;
} Session;

void fallback(Session *s, HANDLE child);

IMPORT LONG InterlockedCompareExchange(volatile LONG *, LONG, LONG);
IMPORT LONG InterlockedExchange(volatile LONG *, LONG);
IMPORT DWORD GetModuleFileNameW(HANDLE, WCHAR *, DWORD);
IMPORT BOOL TerminateProcess(HANDLE, DWORD);

static inline BOOL expired(const Session *s, LONG phase)
{
    /* Read the heartbeat first. A concurrent repaint may be one tick newer
       than a previously sampled clock, which looks like a wraparound. */
    DWORD last = (DWORD)s->paint, now = GetTickCount(), age = now - s->started;
    return age >= LIMIT_MS ||
           (phase == STARTING && age >= START_MS) ||
           (phase == PROMPT && age >= PROMPT_MS) ||
           ((phase == CHECKING || phase == OPENING) && now - s->approved >= START_MS) ||
           (phase == LIVE && now - last >= PAINT_MS);
}

static inline Session *map_session(BOOL existing)
{
    SetLastError(0);
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0,
                                        existing ? 0 : sizeof(Session), CONTROL_NAME);
    if (!mapping || (GetLastError() == ERROR_ALREADY_EXISTS) != existing)
        return NULL;
    /* Keep this handle until process exit, including while waiting for STOPPED. */
    return MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof(Session));
}

static inline BOOL identity(WCHAR path[260], BYTE build[32])
{
    DWORD length = GetModuleFileNameW(NULL, path, 260);
    return length && length < 260 && check_image(path, build);
}

static inline BOOL cancel(Session *s)
{
    for (;;) {
        LONG phase = s->phase;
        if (phase < STARTING || phase >= STOPPING)
            return phase == STOPPING;
        if (InterlockedCompareExchange(&s->phase, STOPPING, phase) == phase)
            return TRUE;
    }
}

/* A result must not need a tap to give the screen back. */
static inline void notice(HINSTANCE instance, LPCTSTR text)
{
    IMPORT HWND CreateWindowExW(unsigned, LPCTSTR, LPCTSTR, unsigned, int, int, int, int,
                                HWND, HANDLE, HINSTANCE, void *);
    IMPORT BOOL UpdateWindow(HWND);
    IMPORT BOOL DestroyWindow(HWND);
    HWND app = FindWindowW(L"AppMain", NULL);
    if (!app || !IsWindowVisible(app) || camera_visible() || FindWindowW(PREVIEW_CLASS, NULL))
        return;
    HWND window = CreateWindowExW(0, L"STATIC", text, 0x98800201u, 70, 196, 660, 88,
                                  NULL, NULL, instance, NULL);
    if (window) {
        if (UpdateWindow(window)) {
            NKDbgPrintfW(L"MN preview notice\n");
            for (int i = 0; i < 20 && !camera_visible(); ++i)
                Sleep(100);
        }
        DestroyWindow(window);
    }
}
