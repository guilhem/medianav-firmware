/* SPDX-License-Identifier: MIT */
#include "protocol.h"

IMPORT int MessageBoxW(HWND, LPCTSTR, LPCTSTR, unsigned);

static Session *session;
static HANDLE supervisor;

/* Independent of the paint loop and of the USB/stock checks. A dead launcher
   and a frozen window must not leave the window in front of LG indefinitely. */
static DWORD watchdog(LPVOID unused)
{
    (void)unused;
    for (;;) {
        DWORD result = WaitForSingleObject(supervisor, 50);
        LONG phase = session->phase;
        if (result != WAIT_TIMEOUT || phase >= STOPPING || expired(session, phase))
            break;
    }
    cancel(session);
    /* Windows CE's current-process pseudo handle. No external PID lookup. */
    for (int attempt = 0; attempt < 2; ++attempt) {
        TerminateProcess((HANDLE)0x42, 1);
        Sleep(50);
    }
    /* Both attempts returned. Cover a missing or blocked owner as well. */
    WaitForSingleObject(supervisor, 3000);
    fallback(session, NULL);
    return 1;
}

static BOOL valid(LONG phase)
{
    if (WaitForSingleObject(supervisor, 0) != WAIT_TIMEOUT) {
        cancel(session);
        return FALSE;
    }
    return !camera_visible() && session->phase == phase && !expired(session, phase);
}

/* Only the winner of the CHECKING -> OPENING transition may show a window.
   A stop requested before this point cannot be undone by a late start. */
BOOL start_view(void)
{
    if (!valid(CHECKING))
        return FALSE;
    return InterlockedCompareExchange(&session->phase, OPENING, CHECKING) == CHECKING &&
           view_active();
}

BOOL view_active(void)
{
    LONG phase = session->phase;
    return (phase == OPENING || phase == LIVE) && valid(phase);
}

BOOL preview_painted(void)
{
    if (!view_active())
        return FALSE;
    InterlockedExchange(&session->paint, GetTickCount());
    if (InterlockedCompareExchange(&session->phase, LIVE, OPENING) == OPENING)
        NKDbgPrintfW(L"MN preview ready\n");
    return session->phase == LIVE;
}

int run_view(HINSTANCE instance, Session *s, HANDLE guard)
{
    enum { YES_NO_DEFAULT_NO = 0x104, YES = 6 };
    session = s;
    supervisor = guard;
    if (!valid(STARTING) ||
        InterlockedCompareExchange(&s->phase, PROMPT, STARTING) != STARTING)
        return 1;
    HANDLE thread = CreateThread(NULL, 0, watchdog, NULL, 0, NULL);
    if (!thread || !valid(PROMPT))
        return 1;
    CloseHandle(thread);
    NKDbgPrintfW(L"MN preview confirm\n");
    if (MessageBoxW(NULL, L"Ouvrir l'aperçu temporaire sur banc ?\nArrêt demandé à 30 s. Laisser la clé branchée.",
                    L"Media Nav 9.1.3", YES_NO_DEFAULT_NO) != YES) {
        NKDbgPrintfW(L"MN preview cancelled\n");
        return 1;
    }
    s->approved = GetTickCount();
    NKDbgPrintfW(L"MN preview checking\n");
    if (!valid(PROMPT) || InterlockedCompareExchange(&s->phase, CHECKING, PROMPT) != PROMPT ||
        check_stock(&s->phase) != STOCK_MATCH || !valid(CHECKING)) {
        NKDbgPrintfW(L"MN preview refused\n");
        return 1;
    }
    return preview(instance);
}
