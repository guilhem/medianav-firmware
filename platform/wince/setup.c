/* SPDX-License-Identifier: MIT */
/* Launch this exact image twice, as owner and as a bounded UI. No staging. */
#include "protocol.h"

IMPORT DWORD GetWindowThreadProcessId(HWND, DWORD *);
IMPORT HANDLE OpenProcess(DWORD, BOOL, DWORD);
IMPORT int lstrcmpiW(LPCTSTR, LPCTSTR);
IMPORT BOOL GetExitCodeThread(HANDLE, DWORD *);

int run_view(HINSTANCE instance, Session *session, HANDLE guard);

static DWORD owner(HWND window)
{
    DWORD pid = 0;
    return window && GetWindowThreadProcessId(window, &pid) ? pid : 0;
}

static BOOL stock(HWND app, DWORD pid)
{
    enum { SYNCHRONIZE_QUERY = 0x00100400 };
    HANDLE lg = pid ? OpenProcess(SYNCHRONIZE_QUERY, FALSE, pid) : NULL;
    if (!lg)
        return FALSE;
    WCHAR path[260];
    DWORD length = GetModuleFileNameW(lg, path, 260);
    BOOL ok = length && length < 260 && !lstrcmpiW(path, LG_APP)
        && WaitForSingleObject(lg, 0) == WAIT_TIMEOUT && owner(app) == pid
        && app == FindWindowW(L"AppMain", NULL) && IsWindowVisible(app);
    CloseHandle(lg);
    return ok;
}

/* A missed stop stays unconfirmed. Keep the LG activation off the owner
   thread because either LG or the stuck foreground window can block it. */
static struct {
    HWND app, camera, front;
    DWORD pid, child, started;
} focus;

static BOOL may_return(HWND front)
{
    /* CE can leave the hidden camera as foreground after reverse ends. */
    return front && (front == focus.camera || owner(front) == focus.child);
}

static DWORD try_lg(LPVOID unused)
{
    (void)unused;
    HWND front = GetForegroundWindow();
    if (front != focus.front || !may_return(front) || !stock(focus.app, focus.pid))
        return 1;
    SendMessageW(focus.app, 0, 0, 0); /* WM_NULL. Only this helper may block. */
    if (!stock(focus.app, focus.pid) || !may_return(front) || GetForegroundWindow() != front ||
        FindWindowW(L"RVC WND", NULL) != focus.camera || IsWindowVisible(focus.camera) ||
        GetTickCount() - focus.started >= 750)
        return 1;
    SetForegroundWindow(focus.app);
    NKDbgPrintfW(L"MN preview focus call returned\n");
    return owner(GetForegroundWindow()) == focus.pid && !camera_visible() ? 0 : 1;
}

void fallback(Session *s, HANDLE child)
{
    if (!s->child || InterlockedCompareExchange(&s->fallback, 1, 0))
        return;
    focus.child = s->child;
    focus.camera = FindWindowW(L"RVC WND", NULL);
    DWORD result = 1, quiet = GetTickCount();
    /* Reverse can outlast the session. Only wait while this child is alive.
       When running inside the child the thread dies with it. */
    BOOL deferred = FALSE;
    while (focus.camera && FindWindowW(L"RVC WND", NULL) == focus.camera &&
           s->phase == STOPPING && owner(focus.app) == focus.pid &&
           (!child || WaitForSingleObject(child, 0) == WAIT_TIMEOUT)) {
        HWND front = GetForegroundWindow();
        if (IsWindowVisible(focus.camera)) {
            focus.front = NULL;
        } else if (!may_return(front)) {
            /* Reverse may already be over. Let other services yield on their own. */
            if (!owner(front) || front == focus.app)
                break;
            if (!deferred)
                NKDbgPrintfW(L"MN preview waiting for foreground\n");
            deferred = TRUE;
            focus.front = NULL;
        } else if (focus.front != front) {
            focus.front = front;
            quiet = GetTickCount();
        } else if (GetTickCount() - quiet >= 250) {
            focus.started = GetTickCount();
            HANDLE thread = CreateThread(NULL, 0, try_lg, NULL, 0, NULL);
            if (thread) {
                if (WaitForSingleObject(thread, 1000) == 0 && !GetExitCodeThread(thread, &result))
                    result = 1;
                CloseHandle(thread);
            }
            break;
        }
        Sleep(50);
    }
    NKDbgPrintfW(result ? L"MN preview LG fallback unconfirmed\n" :
                         L"MN preview LG focus seen without confirmed exit\n");
}

static int refused(HINSTANCE instance)
{
    NKDbgPrintfW(L"MN preview refused\n");
    notice(instance, L"Aperçu refusé. Vérifier le support et le système LG 9.1.3.");
    return 1;
}

static int supervise(Session *s, Process child, HWND app, DWORD pid, LPCTSTR source)
{
    BOOL launched = FALSE, stopped;
    DWORD checked = GetTickCount();
    CloseHandle(child.thread);
    while (WaitForSingleObject(child.process, 50) == WAIT_TIMEOUT) {
        LONG phase = s->phase;
        if (phase >= STOPPING || expired(s, phase) || camera_visible() ||
            owner(app) != pid || !IsWindowVisible(app))
            break;
        if (GetTickCount() - checked >= 500) {
            checked = GetTickCount();
            if (GetFileAttributesW(source) == (DWORD)-1) {
                NKDbgPrintfW(L"MN preview source lost\n");
                break;
            }
        }
        if (phase == LIVE && !launched && owner(FindWindowW(PREVIEW_CLASS, NULL)) == child.pid) {
            launched = TRUE;
            NKDbgPrintfW(L"MN preview launched\n");
        }
    }
    cancel(s);
    /* Do not release the session or claim a return on an unconfirmed exit.
       Only the handle returned by our own CreateProcess can be terminated. */
    if (WaitForSingleObject(child.process, 100) != 0) {
        NKDbgPrintfW(L"MN preview stopping\n");
        TerminateProcess(child.process, 1);
    }
    stopped = WaitForSingleObject(child.process, 2000) == 0;
    if (!stopped) {
        NKDbgPrintfW(L"MN preview stop unconfirmed\n");
        fallback(s, child.process);
        /* A late exit cannot confirm the display handoff to a waiting RestoreLG. */
        if (WaitForSingleObject(child.process, 0) == 0)
            NKDbgPrintfW(L"MN preview late exit\n");
        CloseHandle(child.process);
        return 1;
    }
    CloseHandle(child.process);
    /* Finish the handoff before RestoreLG can start its own disk scan. */
    if (!camera_visible() && stock(app, pid)) {
        if (owner(GetForegroundWindow()) != pid && !camera_visible())
            SetForegroundWindow(app);
        if (owner(GetForegroundWindow()) == pid && !camera_visible()) {
            NKDbgPrintfW(L"MN preview LG foreground\n");
            InterlockedExchange(&s->phase, STOPPED);
            return launched ? 0 : 1;
        }
    }
    if (camera_visible()) {
        NKDbgPrintfW(L"MN preview yielded to camera\n");
        InterlockedExchange(&s->phase, STOPPED);
        return 0;
    }
    NKDbgPrintfW(L"MN preview LG unconfirmed\n");
    return 1;
}

static void token(WCHAR *text, DWORD started)
{
    for (int i = 0; i < 8; ++i)
        text[5 + i] = L"0123456789abcdef"[(started >> (28 - i * 4)) & 15];
}

int WinMain(HINSTANCE instance, HINSTANCE previous, WCHAR *command, int show)
{
    (void)previous; (void)show;
    WCHAR path[260], arg[] = L"view.00000000";
    BYTE build[32];
    BOOL child = command && *command;
    if (!identity(path, build))
        return child ? 1 : refused(instance);
    SetLastError(0);
    if (!child) {
        HANDLE lock = CreateMutexW(NULL, TRUE, L"MediaNavDashboardSetup");
        if (!lock || GetLastError() == ERROR_ALREADY_EXISTS)
            return refused(instance);
        SetLastError(0);
    }
    HANDLE guard = CreateMutexW(NULL, !child, GUARD_NAME);
    if (!guard || (GetLastError() == ERROR_ALREADY_EXISTS) != child)
        return child ? 1 : refused(instance);
    Session *s = map_session(child);
    if (!s)
        return child ? 1 : refused(instance);
    focus.app = FindWindowW(L"AppMain", NULL);
    focus.pid = owner(focus.app);
    if (child) {
        token(arg, s->started);
        if (lstrcmpiW(arg, command) || memcmp(build, s->build, sizeof build) ||
            !stock(focus.app, focus.pid))
            return 1;
        return run_view(instance, s, guard);
    }
    memcpy(s->build, build, sizeof build);
    s->started = GetTickCount();
    InterlockedExchange(&s->phase, STARTING);
    token(arg, s->started);
    Process view;
    enum StockStatus status = check_stock(&s->phase);
    if (s->phase == STOPPING) {
        /* No child exists. Acknowledge only after the current read has ended. */
        InterlockedExchange(&s->phase, STOPPED);
        NKDbgPrintfW(L"MN preview startup cancelled\n");
        return 1;
    }
    NKDbgPrintfW(L"MN preview files %u\n", (unsigned)status);
    if (status != STOCK_MATCH || !stock(focus.app, focus.pid) || camera_visible() ||
        FindWindowW(PREVIEW_CLASS, NULL) || s->phase != STARTING || expired(s, STARTING) ||
        !CreateProcessW(path, arg, NULL, NULL, FALSE, 0, NULL, NULL, NULL, &view)) {
        InterlockedExchange(&s->phase, STOPPED);
        return refused(instance);
    }
    s->child = view.pid;
    return supervise(s, view, focus.app, focus.pid, path);
}
